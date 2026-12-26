// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/hash.h"
#include "core/sync.h"

#include "vm/alloc.h"
#include "vm/stream.h"
#include "vm/value.h"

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

        if (pipe->writeClosed) {
            NSyncMuUnlock(&pipe->lock);
            return (StreamItem){ PackIface(ErrEOF) };
        }

        if (i < 64) {
            AtomicYield();
            continue;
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
        return next(self);
    }
    return item;
}

static void pipeFree(void *self) {
    Pipe *pipe = self;

    FREE(pipe->onFullClose);
}

static Error pipeWriteClose(void *self) {
    Pipe *pipe = self;

    NSyncMuLock(&pipe->lock);
    defer { NSyncMuUnlock(&pipe->lock); }

    pipe->writeClosed = true;
    return NoError;
}

static Error pipeReadClose(void *self) {
    Pipe *pipe = self;

    NSyncMuLock(&pipe->lock);
    defer { NSyncMuUnlock(&pipe->lock); }

    if (pipe->readClosed) {
        return NoError;
    }

    pipe->readClosed = true;
    for (u32 i = pipe->r; i != pipe->w; i++) {
        u32 idx = i % pipe->n;
        FreeStreamItem(pipe->ring[idx]);
        pipe->ring[idx] = (StreamItem){};
    }
    return NoError;
}

static void pipeWriteFree(void *self) {
    Pipe *pipe = self;
    bool readFreed;
    {
        NSyncMuLock(&pipe->lock);
        defer { NSyncMuUnlock(&pipe->lock); }

        pipe->writeClosed = true;
        pipe->writeFreed  = true;
        readFreed = pipe->readFreed;
    }
    NSyncCVBroadcast(&pipe->canWrite);
    NSyncCVBroadcast(&pipe->canRead);

    if (readFreed) {
        pipeFree(pipe);
    }
}

static void pipeReadFree(void *self) {
    Pipe *pipe = self;
    bool writeFreed;
    {
        NSyncMuLock(&pipe->lock);
        defer { NSyncMuUnlock(&pipe->lock); }

        if (!pipe->readClosed) for (u32 i = pipe->r; i != pipe->w; i++) {
            u32 idx = i % pipe->n;
            FreeStreamItem(pipe->ring[idx]);
            pipe->ring[idx] = (StreamItem){};
        }

        pipe->readClosed = true;
        pipe->readFreed  = true;
        writeFreed = pipe->writeFreed;
    }
    NSyncCVBroadcast(&pipe->canWrite);
    NSyncCVBroadcast(&pipe->canRead);

    if (writeFreed) {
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

IMPLEMENT_CUSTOM(Job,  PipeWriteCloser, Pipe)
    .selfTI = &PipeTI,
    .Do = pipeWriteClose,
END_IMPLEMENT

IMPLEMENT_CUSTOM(Job,  PipeReadCloser, Pipe)
    .selfTI = &PipeTI,
    .Do = pipeReadClose,
END_IMPLEMENT

IMPLEMENT_CUSTOM(Freer,  PipeWriteFreer, Pipe)
    .selfTI = &PipeTI,
    .Free = pipeWriteFree,
END_IMPLEMENT

IMPLEMENT_CUSTOM(Freer,  PipeReadFreer, Pipe)
    .selfTI = &PipeTI,
    .Free = pipeReadFree,
END_IMPLEMENT
