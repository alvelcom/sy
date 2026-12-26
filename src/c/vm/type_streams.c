// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "errno.h"
#include "unistd.h"

#include "core/freer.h"
#include "core/hash.h"

#include "vm/alloc.h"
#include "vm/stream.h"
#include "vm/value.h"

struct ALIGN32 SStream {
    STORED_HEADER;

    ARC      *arc;
    Interface stream; // Either SinkImp or SrcImp
    Job       closer;
    bool      closed;
};

IMPLEMENT_PROTO(Freer, VStreamFreer,    Stored);
IMPLEMENT_PROTO(Freer, VStreamFreerDec, Stored);

Value WrapSource(Zone *z, SrcImp imp, ARC CONSUME *arc, Job closer) {
    assert(imp.tab != NULL);
    struct SStream *s = (void *)ZAlloc(z, VSource, ZSIZEOF(struct SStream));
    s->arc = arc;
    s->stream = I2SI(imp);
    s->closer = closer;
    s->closed = false;
    return (Value){ .ref = {
        .hdr = VTDTorHdr(VSource),
        .ptr = (void *)s,
    }};
}

Value WrapSink(Zone *z, SinkImp imp, ARC CONSUME *arc, Job closer) {
    assert(imp.tab != NULL);
    struct SStream *s = (void *)ZAlloc(z, VSink, ZSIZEOF(struct SStream));
    s->arc = arc;
    s->stream = I2SI(imp);
    s->closer = closer;
    s->closed = false;
    return (Value){ .ref = {
        .hdr = VTDTorHdr(VSink),
        .ptr = (void *)s,
    }};
}

#define TN(value) (VType(in) == VSink ? S("sink") : S("source"))

Error vStreamFormat(Value in, struct Format f, Writer w) {
    struct SStream *s = (void *)in.ref.ptr;
    return FPrintf(w, "(panic %s %x)", TN(in), s->stream.self);
}

Error vStreamPretty(Value in, RichBlock b) {
    struct SStream *s = (void *)in.ref.ptr;
    return RichPrint(b, "(panic ", TN(in), " ", F(.verb='x'), (i64)(intptr_t)s->stream.self, ")");
}

Error vStreamClose(Value CONSUME in) {
    defer { VRelease(in); }

    struct SStream *s = (void *)in.ref.ptr;
    if (Atomic(test_and_set, Relaxed, &s->closed)) {
        // already closed
        return NoError;
    }
    if (s->closer.tab == NULL) {
        return NoError;
    }
    return ICALL(s->closer, Do);
}

static void sStreamFree(void *self) {
    struct SStream *s = self;
    ARCFree(s->arc);
    ZFree(self);
}
IMPLEMENT_CUSTOM(Freer, VStreamFreer, Stored)
    .Free = sStreamFree,
END_IMPLEMENT

static void sStreamFreeDec(void *stored) {
    SReleaseWithFreer(stored, &VStreamFreer);
}
IMPLEMENT_CUSTOM(Freer, VStreamFreerDec, Stored)
    .Free = sStreamFreeDec,
END_IMPLEMENT

T3(SrcImp, ARCPtr, Error) vSourceAsSource(Value CONSUME in) {
    struct SStream *s = (void *)in.ref.ptr;
    defer { VRelease(in); }

    return (T3(SrcImp, ARCPtr, Error)){
        ._1 = AS(s->stream, SrcImp),
        ._2 = ARCClone(s->arc),
    };
}

T3(SinkImp, ARCPtr, Error) vSinkAsSink(Value CONSUME in) {
    struct SStream *s = (void *)in.ref.ptr;
    defer { VRelease(in); }

    return (T3(SinkImp, ARCPtr, Error)){
        ._1 = AS(s->stream, SinkImp),
        ._2 = ARCClone(s->arc),
    };
}
