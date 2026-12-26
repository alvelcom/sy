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
