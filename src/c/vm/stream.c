// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/defer.h"
#include "core/freer.h"
#include "core/reflection.h"

#include "vm/stream.h"

TYPE_INFO_IFACE(SinkImp);
TYPE_INFO_IFACE(SrcImp);

Error streamItemFormat(void *ptr, struct Format fmt, Writer w) {
    StreamItem *item = ptr;

    DirectReader dr = AS(item->value, DirectReader);
    if (dr.tab) {
        return FPrintf(
            w, "{%v, .arc=%v}", dr, MkIface(ARCTI, item->arc)
        );
    } else {
        return FPrintf(
            w, "{%v, .isBatch = %d}",
            MkIface(ValueFormatter, &item->value), item->isBatch
        );
    }
}

void FreeStreamItem(StreamItem item) {
    DirectReader br = AS(item.value, DirectReader);
    if (br.tab) {
        ARCFree(item.arc);
    } else {
        VRelease(item.value);
    }
}

TYPE_INFO(StreamItem, .Format = streamItemFormat);

/*
 * Pipe
 */

Pipe InitPipe(u32 size, StreamItem ring[size], Freer onFullClose) {
    assert(size > 0);
    assert(__builtin_popcount(size) == 1); // make sure size is a power of 2

    return (Pipe){
        .ring = ring,
        .n    = size,
        .onFullClose = onFullClose,
    };
}

static Error push(Pipe *pipe, StreamItem item) {
    NSyncMuLock(&pipe->lock);
    defer { NSyncMuUnlock(&pipe->lock); }

    u32 w;
    for (u32 i = 0; ; i++) {
        if (pipe->readClosed) {
            FreeStreamItem(item);
            return ErrEnough;
        }

        w = Atomic(load_n, Relaxed, &pipe->w);
        u32 r = Atomic(load_n, Acquire, &pipe->r);
        if (w != r + pipe->n) {
            break;
        }

        if (IsThreadCanceled()) {
            FreeStreamItem(item);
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
    return push(self, (StreamItem){ .value = v, .isBatch = 0 });
}

static Error pipePutReader(void *self, DirectReader r, ARC *arc) {
    return push(self, (StreamItem){ .value = PackIface(r), .arc = arc });
}

static Error pipePutBatch(void *self, CONSUME Value v) {
    return push(self, (StreamItem){ .value = v, .isBatch = true });
}

static StreamItem next(void *self) {
    Pipe *pipe = self;
    assert(pipe);

    NSyncMuLock(&pipe->lock);

    u32 r, w;
    for (u32 i = 0; ; i++) {
        if (IsThreadCanceled()) {
            NSyncMuUnlock(&pipe->lock);
            return (StreamItem){ PackIface(ErrInterrupted) };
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
            return (StreamItem){ PackIface(ErrEOF) };
        }

        NSyncCVWait(&pipe->canRead, &pipe->lock, ThreadStopNote());
    }

    bool repeat = false;
    u32 idx = r % pipe->n;
    StreamItem item = pipe->ring[idx];
    DirectReader dr = AS(item.value, DirectReader);
    if (dr.tab) {
        Error err = ICALL(dr, Read, NULL, 0);
        if (!err.tab) {
            // DirectReader is good, return it
            item.arc = ARCClone(item.arc);
            NSyncMuUnlock(&pipe->lock);
            return item;
        }
        if (!ErrEq(err, ErrEOF)) {
            FreeStreamItem(item);
            item = (StreamItem){ PackIface(err) };
        } else {
            // err is ErrEOF, continue to the next item
            FREE(err);
            FreeStreamItem(item);
            item = (StreamItem){};
            repeat = true;
        }
    }

    pipe->ring[idx] = (StreamItem){};
    Atomic(store_n, Release, &pipe->r, r + 1);
    NSyncMuUnlock(&pipe->lock);
    NSyncCVBroadcast(&pipe->canWrite);

    if (repeat) {
        MUST_TAIL return next(self);
    }
    return item;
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
            FreeStreamItem(pipe->ring[idx]);
            pipe->ring[idx] = (StreamItem){};
        }
    }
    NSyncCVBroadcast(&pipe->canWrite);
    NSyncCVBroadcast(&pipe->canRead);

    if (writeClosed) {
        pipeFree(pipe);
    }
}

TYPE_INFO_FIELDS(Pipe)
    TIFIELD(Pipe, ring,   &StreamItemTI, .deref=true, .array=true, .arraySizeU32=offsetof(Pipe, n)),
    TIFIELD(Pipe, n, &u32TI),
    TIFIELD(Pipe, r, &u32TI),
    TIFIELD(Pipe, w, &u32TI),
    TIFIELD(Pipe, lock,     &NSyncMuPtrTI),
    TIFIELD(Pipe, canRead,  &NSyncCVPtrTI),
    TIFIELD(Pipe, canWrite, &NSyncCVPtrTI),
END_TYPE_INFO_FIELDS

IMPLEMENT(SrcImp, Pipe)
    .Next = next,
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

static StreamItem readerNext(void *self) {
    DirectReader *dr = self;
    Error err = ICALL(*dr, Read, NULL, 0);
    if (err.tab) {
        return (StreamItem){ PackIface(err) };
    }
    return (StreamItem){ PackIface(*dr) };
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
    if (!box->used) {
        return PackIface(ErrEOF);
    }
    if (box->overflow) {
        MClean(&box->m);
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
static StreamItem emptyNext(void *self) {
    return (StreamItem){ PackIface(ErrEOF) };
}
static Error emptyPut(void *self, CONSUME Value v) {
    VRelease(v);
    return NoError;
}
static Error emptyPutReader(void *self, DirectReader dr, ARC *arc) {
    ARCFree(arc);
    return NoError;
}

IMPLEMENT(SrcImp, Empty)
    .Next = emptyNext,
END_IMPLEMENT
IMPLEMENT(SinkImp, Empty)
    .Put      = emptyPut,
    .PutBatch = emptyPut,
    .PutReader = emptyPutReader,
END_IMPLEMENT
