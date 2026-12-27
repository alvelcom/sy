// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "errno.h"
#include "unistd.h"

#include "core/freer.h"
#include "core/hash.h"

#include "vm/alloc.h"
#include "vm/stream.h"
#include "vm/value.h"

// SFD owns a file descriptor
struct ALIGN32 SFD {
    STORED_HEADER;
    int fd;

    atomic bool closed;

    DirectWriter writer;
    DirectReader reader;

    ARC1 arc;

    struct LockedLineReader lockedReader;
    char buf[];
};

IMPLEMENT_PROTO(Freer, VFDFreer,    Stored);
IMPLEMENT_PROTO(Freer, VFDFreerDec, Stored);

Value MkVFD(Zone *z, int fd, bool isWriter) {
    assert(fd >= 0);
    isize size = ZSIZEOF(struct SFD);
    if (!isWriter) {
        size = 4096 / ValueSize;
    }
    struct SFD *s = (void *)ZAlloc(z, VFD, size);
    s->fd = fd;
    if (isWriter) {
        s->writer = MkFDWriter(fd);
    } else {
        s->lockedReader = (struct LockedLineReader){
            .r = MkFDReader(fd),
            .buf = SLICE_FROM_FAM(Bytes, s, buf, (1 + s->size)*ValueSize),
        };
        s->reader = MkIface(LockedLineReader, &s->lockedReader);
    }
    s->closed = false;
    s->arc = MkARC(false, 1, MkIface(VFDFreerDec, (Stored *)(void *)s));
    s->arc.arc.counter = 0;
    return (Value){ .ref = {
        .hdr = VTDTorHdr(VFD),
        .ptr = (void *)s,
    }};
}

Error vFDFormat(Value in, struct Format f, Writer w) {
    struct SFD *s = (void *)in.ref.ptr;
    return FPrintf(w, "(panic fd %d)", s->fd);
}

Error vFDPretty(Value in, RichBlock b) {
    struct SFD *s = (void *)in.ref.ptr;
    return RichPrint(b, "(panic fd ", s->fd, ")");
}

u128 vFDHash(Value in, u128 chain) {
    struct SFD *s = (void *)in.ref.ptr;
    u128 val = { (intptr_t)s, s->fd };
    return Hash128(val, chain);
}

i8 vFDCompare(Value a, Value b) {
    struct SFD *sa = (void *)a.ref.ptr;
    struct SFD *sb = (void *)b.ref.ptr;
    if (sa == sb) {
        return 0;
    }
    return CMP(sa->fd, sb->fd);
}

static Error vFDCloseJob(void *self) {
    struct SFD *s = self;

    if (Atomic(test_and_set, Relaxed, &s->closed)) {
        // already closed
        return NoError;
    }
    if (close(s->fd)) {
        return LastErrNo();
    }
    return NoError;
}
IMPLEMENT_CUSTOM(Job, vFDCloser, Stored)
    .Do = vFDCloseJob,
END_IMPLEMENT

Error vFDClose(Value CONSUME in) {
    defer { VRelease(in); }

    return vFDCloseJob((void *)in.ref.ptr);
}

void sFDFree(void *self) {
    FREE(vFDCloseJob(self));
    ZFree(self);
}
IMPLEMENT_CUSTOM(Freer, VFDFreer, Stored)
    .Free = sFDFree,
END_IMPLEMENT

static void sFDFreeDec(void *stored) {
    SReleaseWithFreer(stored, &VFDFreer);
}
IMPLEMENT_CUSTOM(Freer, VFDFreerDec, Stored)
    .Free = sFDFreeDec,
END_IMPLEMENT

T3(SrcImp, ARCPtr, Error) vFDAsSource(Value CONSUME in) {
    struct SFD *s = (void *)in.ref.ptr;
    if (s->reader.tab == NULL) {
        VRelease(in);
        return (T3(SrcImp, ARCPtr, Error)){
            ._3 = Errorf("fd", "not a writer"),
        };
    }
    u32 count = Atomic(fetch_add, Acquire, &s->arc.arc.counter, 1);
    if (count != 0) {
        VRelease(in);
    } else {
        VUnBorrow(in);
    }
    return (T3(SrcImp, ARCPtr, Error)){
        ._1 = MkIface(DirectReaderSrcImp, &s->reader),
        ._2 = &s->arc.arc
    };
}

T3(SinkImp, ARCPtr, Error) vFDAsSink(Value CONSUME in) {
    struct SFD *s = (void *)in.ref.ptr;
    if (s->writer.tab == NULL) {
        VRelease(in);
        return (T3(SinkImp, ARCPtr, Error)){
            ._3 = Errorf("fd", "not a writer"),
        };
    }
    u32 count = Atomic(fetch_add, Acquire, &s->arc.arc.counter, 1);
    if (count != 0) {
        VRelease(in);
    } else {
        VUnBorrow(in);
    }
    return (T3(SinkImp, ARCPtr, Error)){
        ._1 = MkIface(DirectWriterSinkImp, &s->writer),
        ._2 = &s->arc.arc
    };
}
