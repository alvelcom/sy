// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/defer.h"
#include "core/freer.h"
#include "core/reflection.h"

#include "vm/stream.h"

TYPE_INFO_IFACE(SinkImp);
TYPE_INFO_IFACE(SrcImp);

/*
 * Pipe
 */

Pipe InitPipe(u32 size, PipeItem ring[size], Freer onFullClose) {
    assert(size > 0);
    assert(__builtin_popcount(size) == 1); // make sure size is a power of 2

    return (Pipe){
        .ring = ring,
        .n    = size,
        .onFullClose = onFullClose,
    };
}

static void freePipeItem(PipeItem item) {
    DirectReader br = AS(item.v, DirectReader);
    if (br.tab) {
        FREE(item.freer);
    } else {
        VRelease(item.v);
    }
}

static Error push(Pipe *pipe, PipeItem item) {
    NSyncMuLock(&pipe->lock);
    defer { NSyncMuUnlock(&pipe->lock); }

    u32 w;
    for (u32 i = 0; ; i++) {
        if (pipe->readClosed) {
            freePipeItem(item);
            return ErrEnough;
        }

        w = Atomic(load_n, Relaxed, &pipe->w);
        u32 r = Atomic(load_n, Acquire, &pipe->r);
        if (w != r + pipe->n) {
            break;
        }

        if (IsThreadCanceled()) {
            freePipeItem(item);
            return ErrInterrupted;
        }

        if (i < 64) {
            AtomicYield();
            continue;
        }
        NSyncCVWait(&pipe->canWrite, &pipe->lock, ThreadStopNote());
    }

    u32 idx = w % pipe->n;
    pipe->ring[idx] = item;

    Atomic(store_n, Release, &pipe->w, w + 1);
    NSyncCVBroadcast(&pipe->canRead);
    return NoError;
}

static Error pipePutValue(void *self, CONSUME Value v) {
    VSEEN(v, CODE_LOCATION);
    return push(self, (PipeItem){ .v = v, .isBatch = false });
}

static Error pipePutReader(void *self, DirectReader r, Freer f) {
    return push(self, (PipeItem){ .v = PackIface(r), .freer = f });
}

static Error pipePutBatch(void *self, CONSUME Value v) {
    VSEEN(v, CODE_LOCATION);
    return push(self, (PipeItem){ .v = v, .isBatch = true });
}

static Value next(void *self) {
    Pipe *pipe = self;
    assert(pipe);

    NSyncMuLock(&pipe->lock);

    u32 r;
    for (u32 i = 0; ; i++) {
        if (IsThreadCanceled()) {
            NSyncMuUnlock(&pipe->lock);
            return PackIface(ErrInterrupted);
        }

        r     = Atomic(load_n, Relaxed, &pipe->r);
        u32 w = Atomic(load_n, Acquire, &pipe->w);
        if (w != r) {
            break;
        }

        if (i < 64) {
            AtomicYield();
            continue;
        }

        if (pipe->writeClosed) {
            NSyncMuUnlock(&pipe->lock);
            return PackIface(ErrEOF);
        }

        NSyncCVWait(&pipe->canRead, &pipe->lock, ThreadStopNote());
    }

    bool repeat = false;
    u32 idx = r % pipe->n;
    PipeItem item = pipe->ring[idx];
    DirectReader dr = AS(item.v, DirectReader);
    if (dr.tab) {
        Error err = ICALL(dr, Read, NULL, 0);
        if (!err.tab) {
            NSyncMuUnlock(&pipe->lock);
            return PackIface(dr);
        }
        if (!ErrEq(err, ErrEOF)) {
            NSyncMuUnlock(&pipe->lock);
            return PackIface(err);
        }

        FREE(err);
        FREE(item.freer);
        repeat = true;
    } else if (item.isBatch) {
        i64 len = VLen(item.v);
        if (len) {
            Value row = VIndexTake(item.v, 0);
            Value rest = VSubSlice(item.v, 1, len);
            Error err = AS(rest, Error);
            if (unlikely(err.tab)) {
                Panicf("can't take a bite from a batch: %w", err);
            }
            pipe->ring[idx].v = rest;
            NSyncMuUnlock(&pipe->lock);
            return row;
        }
        VRelease(item.v);
        repeat = true;
    }

    pipe->ring[idx] = (PipeItem){};
    Atomic(store_n, Release, &pipe->r, r + 1);
    NSyncMuUnlock(&pipe->lock);
    NSyncCVBroadcast(&pipe->canWrite);

    if (repeat) {
        return next(self);
    }
    return item.v;
}

static T2(Value, bool) nextBatch(void *self) {
    Pipe *pipe = self;
    assert(pipe);

    NSyncMuLock(&pipe->lock);

    u32 r, w;
    for (u32 i = 0; ; i++) {
        if (IsThreadCanceled()) {
            NSyncMuUnlock(&pipe->lock);
            return (T2(Value, bool)){ PackIface(ErrInterrupted) };
        }

        r = Atomic(load_n, Relaxed, &pipe->r);
        w = Atomic(load_n, Acquire, &pipe->w);
        if (w != r) {
            break;
        }

        if (i < 64) {
            AtomicYield();
            continue;
        }

        if (pipe->writeClosed) {
            NSyncMuUnlock(&pipe->lock);
            return (T2(Value, bool)){ PackIface(ErrEOF), false };
        }

        NSyncCVWait(&pipe->canRead, &pipe->lock, ThreadStopNote());
    }

    bool repeat = false;
    u32 idx = r % pipe->n;
    PipeItem item = pipe->ring[idx];
    DirectReader dr = AS(item.v, DirectReader);
    if (dr.tab) {
        Error err = ICALL(dr, Read, NULL, 0);
        if (!err.tab) {
            NSyncMuUnlock(&pipe->lock);
            return (T2(Value, bool)){ PackIface(dr), false };
        }
        if (!ErrEq(err, ErrEOF)) {
            NSyncMuUnlock(&pipe->lock);
            return (T2(Value, bool)){ PackIface(err), false };
        }

        FREE(err);
        FREE(item.freer);
        repeat = true;
    }

    pipe->ring[idx] = (PipeItem){};
    Atomic(store_n, Release, &pipe->r, r + 1);
    NSyncMuUnlock(&pipe->lock);
    NSyncCVBroadcast(&pipe->canWrite);

    if (repeat) {
        return nextBatch(self);
    }

    return (T2(Value, bool)){ item.v, item.isBatch };
}

static void pipeFree(void *self) {
    Pipe *pipe = self;

    NSyncMuLock(&pipe->lock);
    Freer onFullClose = pipe->onFullClose;
    NSyncMuUnlock(&pipe->lock);

    FREE(onFullClose);
}

static void pipeWriteClose(void *self) {
    Pipe *pipe = self;
    bool readClosed;
    {
        NSyncMuLock(&pipe->lock);
        defer { NSyncMuUnlock(&pipe->lock); }

        if (pipe->writeClosed) {
            Panicf("pipe: writing end is already closed");
        }
        pipe->writeClosed = true;
        readClosed = pipe->readClosed;
    }
    NSyncCVBroadcast(&pipe->canWrite);
    NSyncCVBroadcast(&pipe->canRead);

    if (readClosed) {
        pipeFree(pipe);
    }
}

static void pipeReadClose(void *self) {
    Pipe *pipe = self;
    bool writeClosed;
    {
        NSyncMuLock(&pipe->lock);
        defer { NSyncMuUnlock(&pipe->lock); }

        if (pipe->readClosed) {
            Panicf("pipe: reading end is already closed");
        }
        pipe->readClosed = true;
        writeClosed = pipe->writeClosed;

        for (u32 i = pipe->r; i != pipe->w; i++) {
            u32 idx = i % pipe->n;
            freePipeItem(pipe->ring[idx]);
            pipe->ring[idx] = (PipeItem){};
        }
    }
    NSyncCVBroadcast(&pipe->canWrite);
    NSyncCVBroadcast(&pipe->canRead);

    if (writeClosed) {
        pipeFree(pipe);
    }
}

Error pipeItemFormat(void *ptr, struct Format fmt, Writer w) {
    PipeItem *item = ptr;

    DirectReader dr = AS(item->v, DirectReader);
    if (dr.tab) {
        return FPrintf(w, "{%v, .freer = %v}", dr, item->freer);
    } else {
        return FPrintf(w, "{%v, .isBatch = %d}",
            MkIface(ValueFormatter, &item->v), item->isBatch);
    }
}

TYPE_INFO(PipeItem, .Format = pipeItemFormat);

TYPE_INFO_FIELDS(Pipe)
    TIFIELD(Pipe, ring,   &PipeItemTI, .deref=true, .array=true, .arraySizeU32=offsetof(Pipe, n)),
    TIFIELD(Pipe, n, &u32TI),
    TIFIELD(Pipe, r, &u32TI),
    TIFIELD(Pipe, w, &u32TI),
    TIFIELD(Pipe, lock,     &NSyncMuPtrTI),
    TIFIELD(Pipe, canRead,  &NSyncCVPtrTI),
    TIFIELD(Pipe, canWrite, &NSyncCVPtrTI),
END_TYPE_INFO_FIELDS

IMPLEMENT(SrcImp, Pipe)
    .Next = next,
    .NextBatch = nextBatch,
END_IMPLEMENT

IMPLEMENT(SinkImp, Pipe)
    .Put       = pipePutValue,
    .PutReader = pipePutReader,
    .PutBatch  = pipePutBatch,
END_IMPLEMENT

IMPLEMENT(Freer, Pipe)
    .Free = pipeFree,
END_IMPLEMENT

IMPLEMENT_CUSTOM(Freer,  PipeWriteCloser, Pipe)
    .selfTI = &PipeTI,
    .Free = pipeWriteClose,
END_IMPLEMENT

IMPLEMENT_CUSTOM(Freer,  PipeReadCloser, Pipe)
    .selfTI = &PipeTI,
    .Free = pipeReadClose,
END_IMPLEMENT

/*
 * DirectWriter-based sink
 */

static Error writerPutValue(void *self, CONSUME Value v) {
    Panicf("not reachable");
}

IMPLEMENT(SinkImp, DirectWriter)
    .Put = writerPutValue,
END_IMPLEMENT

/*
 * DirectReader-based source
 */

static Value readerNext(void *self) {
    DirectReader *dr = self;
    Error err = ICALL(*dr, Read, NULL, 0);
    if (err.tab) {
        return PackIface(err);
    }
    return PackIface(*dr);
}

IMPLEMENT(SrcImp, DirectReader)
    .Next = readerNext,
END_IMPLEMENT

/*
 * Box
 */

static Error boxPut(void *self, CONSUME Value v) {
    Box *box = self;
    NSyncMuLock(&box->lock);
    defer { NSyncMuUnlock(&box->lock); }

    VSEEN(v, CODE_LOCATION);

    if (box->used) {
        VRelease(v);
        box->overflow = true;
        return ErrEnough;
    }
    box->m.v = v;
    box->used = true;
    return NoError;
}

Value BoxFinalize(Box *box) {
    if (!box->used && VZero(box->m.v)) {
        return PackIface(ErrEOF);
    }
    if (box->overflow) {
        return PackIface(ErrEnough);
    }
    return MTake(&box->m);
}

TYPE_INFO_FIELDS(Box)
    TIFIELD(Box, m,    &ValueTI),
    TIFIELD(Box, used, &boolTI),
    TIFIELD(Box, lock, &NSyncMuPtrTI),
END_TYPE_INFO_FIELDS

IMPLEMENT(SinkImp, Box)
    .Put = boxPut,
END_IMPLEMENT

/*
 * Capture Sink
 */

static Error capturePut(void *self, CONSUME Value v) {
    Capture *c = self;
    NSyncMuLock(&c->lock);
    defer { NSyncMuUnlock(&c->lock); }

    VSEEN(v, CODE_LOCATION);

    if (c->closed) {
        VRelease(v);
        return ErrEOF;
    }

    APPEND(c->ex, (MemValue){ v });
    return NoError;
}

static Error capturePutBatch(void *self, CONSUME Value batch) {
    Capture *c = self;
    NSyncMuLock(&c->lock);
    defer { NSyncMuUnlock(&c->lock); }

    VSEEN(batch, CODE_LOCATION);

    if (c->closed) {
        VRelease(batch);
        return ErrEOF;
    }

    APPEND(c->ex, (MemValue){{ .type = VExpand }});
    APPEND(c->ex, (MemValue){ VUnBorrow(batch) });
    return NoError;
}

void captureFree(void *self) {
    Capture *c = self;
    free(c->ex.a);
}

ExValues CaptureClose(Capture *c) {
    NSyncMuLock(&c->lock);
    defer { NSyncMuUnlock(&c->lock); }

    assert(c->closed == false);
    c->closed = true;
    return c->ex;
}

TYPE_INFO_FIELDS(Capture)
    TIFIELD(Capture, ex, &ExValuesTI),
END_TYPE_INFO_FIELDS

IMPLEMENT(SinkImp, Capture)
    .Put      = capturePut,
    .PutBatch = capturePutBatch,
END_IMPLEMENT

IMPLEMENT(Freer, Capture)
    .Free = captureFree,
END_IMPLEMENT

/*
 * Empty source and sink
 */
static Value emptyNext(void *self) {
    return PackIface(ErrEOF);
}
static Error emptyPut(void *self, CONSUME Value v) {
    VRelease(v);
    return NoError;
}

IMPLEMENT(SrcImp, Empty)
    .Next = emptyNext,
END_IMPLEMENT
IMPLEMENT(SinkImp, Empty)
    .Put      = emptyPut,
    .PutBatch = emptyPut,
END_IMPLEMENT
