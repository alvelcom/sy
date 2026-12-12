// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/bufread.h"
#include "core/defer.h"

#include "vm/command.h"

#include "vm/type_version_proto.h"

static Error from(void *self, VM *vm, i32 inLen) {
    assert(inLen == 1);
    assert(vm->argstack.len == 1);

    MemValue *m = &IDX(vm->argstack, 0);
    if (VType(m->v) == VVersion) {
        return NoError;
    }
    if (!VIsStr(m->v)) {
        defer { VMArgsRestore(vm); }
        return Errorf("semver", "can't parse %s, expected a string", VTypeName(m->v));
    }

    char scratch[256];
    T2(Reader, Freer) ret = ValueToReader(MTake(m), sizeof(scratch), scratch);
    Bytes preReleaseBuf = {}, buildBuf = {};
    defer {
        FREE(ret._2);
        free(preReleaseBuf.a);
        free(buildBuf.a);
    }
    Reader r = ret._1;
    Error err = {};

    i64 major = ParseI64(r, &err);
    if (err.tab) goto badInput;

    err = ReaderExpect(r, B("."));
    if (err.tab) goto badInput;

    i64 minor = ParseI64(r, &err);
    if (err.tab) goto badInput;

    i64 patch = 0;

    if (ReaderPeekChar(r, &err) == '.') {
        err = ReaderExpect(r, B("."));
        if (err.tab) goto badInput;

        patch = ParseI64(r, &err);
        if (err.tab) goto badInput;
    }

    Bytes preRelease = {};
    if (ReaderPeekChar(r, &err) == '-') {
        READER_ADVANCE(r, 1);
        preRelease = ReadTillByte(r, '+', &preReleaseBuf, &err);
        if (preRelease.len <= 1) {
            err = Errorf("semver", "pre-release can't be empty");
        }
    }
    err = ErrSkip(err, ErrEOF); 
    if (err.tab) goto badInput;

    Bytes build = {};
    if (ReaderPeekChar(r, &err) == '+') {
        READER_ADVANCE(r, 1);
        build = ReadTillByte(r, 0, &buildBuf, &err);
        if (build.len <= 1) {
            err = Errorf("semver", "build can't be empty");
        }
    }
    err = ErrSkip(err, ErrEOF); 
    if (err.tab) goto badInput;

    if (major > INT32_MAX || minor > INT32_MAX || patch > INT32_MAX) {
        err = Errorf("semver", "version is too big");
        goto badInput;
    }

    m->v = MkSemVer(
        vm->zone, I32(major), I32(minor), I32(patch),
        BytesToStr(preRelease), BytesToStr(build)
    );
    return NoError;

badInput:
    VMArgsRestore(vm);
    return err;
}

static Error to(void *self, VM *vm, i32 inLen) {
    TRY(from(self, vm, inLen));

    MemValue *m = &LAST(vm->argstack);
    Bytes buf = LOCAL(Bytes, 128);
    SHOULD_PASS(vVersionInnerFormat(m->v, MkIface(FixedBytesWriter, &buf)));
    MSet(m, MkStr(vm->zone, BytesToStr(buf)));
    return NoError;
}

IMPLEMENT_CUSTOM(Cmd, FromSingleSemVerCmd, Empty)
    .RunStack = from,
END_IMPLEMENT

IMPLEMENT_CUSTOM(Cmd, ToSingleSemVerCmd, Empty)
    .RunStack = to,
END_IMPLEMENT

IMPLEMENT_CUSTOM(FmtCmd, SemVerFmtCmd, Empty)
    .From = from,
    .To = to,
END_IMPLEMENT
