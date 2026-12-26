// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/hash.h"

#include "vm/alloc.h"
#include "vm/stream.h"
#include "vm/value.h"

// A universal pipe that can hold any pair of reader and writer
struct ALIGN32 SPipe {
    STORED_NORMAL_HEADER;

    MemValue reader;
    MemValue writer;
};

Value MkPipe(Zone *z, Value CONSUME reader, Value CONSUME writer) {
    if (VTypeTab(reader)->AsSource == NULL) {
        Str name = VTypeName(reader);
        VRelease(reader);
        VRelease(writer);
        return PackIface(Errorf(
            "pipe", "%s can't be used a reading end of a pipe", name
        ));
    }
    if (VTypeTab(writer)->AsSink == NULL) {
        Str name = VTypeName(writer);
        VRelease(reader);
        VRelease(writer);
        return PackIface(Errorf(
            "pipe", "%s can't be used a writing end of a pipe", name
        ));
    }
    struct SPipe *s = (void *)ZAlloc(z, VPipe, ZSIZEOF(struct SPipe));
    s->refsBegin = ZOFFSETOF(struct SPipe, reader);
    s->refsEnd  = ZOFFSETOF(struct SPipe, writer) + 1;
    MSet(&s->reader, reader);
    MSet(&s->writer, writer);
    return (Value){ .ref = {
        .hdr = VTNormalHdr(VPipe),
        .ptr = (void *)s,
    }};
}

Error vPipeFormat(Value in, struct Format f, Writer w) {
    struct SPipe *s = (void *)in.ref.ptr;
    return UNTIL_ERROR(
        FPutLit("(panic pipe ", w),
        VFormat(s->reader.v, F(), w),
        FPutLit(" ", w),
        VFormat(s->writer.v, F(), w),
        FPutLit(")", w)
    );
}

Error vPipePretty(Value in, RichBlock b) {
    struct SPipe *s = (void *)in.ref.ptr;
    return UNTIL_ERROR(
        RichPrint(b, "(panic pipe "),
        VPretty(s->reader.v, b),
        RichPrint(b, " "),
        VPretty(s->writer.v, b),
        RichPrint(b, ")")
    );
}

u128 vPipeHash(Value in, u128 chain) {
    struct SPipe *s = (void *)in.ref.ptr;
    return VHash(s->writer.v, VHash(s->reader.v, chain));
}

i8 vPipeCompare(Value a, Value b) {
    struct SPipe *sa = (void *)a.ref.ptr;
    struct SPipe *sb = (void *)b.ref.ptr;
    if (sa == sb) {
        return 0;
    }
    i8 result = VCompare(sa->reader.v, sb->reader.v);
    if (result != 0) {
        return result;
    }
    return VCompare(sa->writer.v, sb->writer.v);
}

Value vPipeIndex(Value CONSUME in, Value field) {
    struct SPipe *s = (void *)in.ref.ptr;
    defer { VRelease(in); }
    VTRY(EXPECT_VSTR(field));
    Str name = VStrRef(&field);
    if (StrEqual(name, S("reader"))) {
        return VReference(s->reader.v);
    }
    if (StrEqual(name, S("writer"))) {
        return VReference(s->writer.v);
    }
    return PackIface(ErrBadKey);
}

Error vPipeClose(Value CONSUME in) {
    struct SPipe *s = (void *)in.ref.ptr;
    defer { VRelease(in); }

    Error errR = {}, errW = {};
    if (VTypeTab(s->reader.v)->Close != NULL) {
        errR = VTypeTab(s->reader.v)->Close(MBorrow(&s->reader));
    }
    if (VTypeTab(s->writer.v)->Close != NULL) {
        errW = VTypeTab(s->writer.v)->Close(MBorrow(&s->writer));
    }

    return ErrJoin(errR, errW);
}

T3(SrcImp, ARCPtr, Error) vPipeAsSource(Value CONSUME pipe) {
    struct SPipe *s = (void *)pipe.ref.ptr;
    defer { VRelease(pipe); }

    return VTypeTab(s->reader.v)->AsSource(MBorrow(&s->reader));
}

T3(SinkImp, ARCPtr, Error) vPipeAsSink(Value CONSUME pipe) {
    struct SPipe *s = (void *)pipe.ref.ptr;
    defer { VRelease(pipe); }

    return VTypeTab(s->writer.v)->AsSink(MBorrow(&s->writer));
}

