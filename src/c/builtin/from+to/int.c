// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <inttypes.h>
#include <math.h>

#include "core/bufread.h"

#include "vm/command.h"

static Error fromInt(void *self, VM *vm, i32 inLen) {
    assert(inLen == 1);
    assert(vm->argstack.len == 1);

    MemValue *m = &IDX(vm->argstack, 0);
    if (VIsStr(m->v)) {
        char scratch[256];
        T2(Reader, Freer) ret = ValueToReader(MTake(m), sizeof(scratch), scratch);
        defer { FREE(ret._2); }
        Error err = {};
        i64 num = ParseI64(ret._1, &err);
        if (!err.tab) {
            err = ErrWrapf(ReaderMustEnd(ret._1), "can't parse number");
        }
        if (err.tab) {
            VMArgsRestore(vm);
            return err;
        }
        
        m->v = MkInt(num);
    }
    if (VType(m->v) == VFloat) {
        f64 f = m->v._float.f;
        if (f > (f64)INT64_MAX || f < (f64)INT64_MIN) {
            defer { VMArgsRestore(vm); }
            return Errorf(
                "int",
                "%~f doesn't fit into a 64-bit signed integer",
                f
            );
        }
        if (f != trunc(f)) {
            defer { VMArgsRestore(vm); }
            return Errorf(
                "int",
                "%~f is off by %.2e from the nearest integer, "
                "please round it explicitly",
                f, fabs(f - round(f))
            );
        }

        m->v = MkInt(f);
    }
    if (VType(m->v) == VBool) {
        m->v = MkInt(m->v._bool.b ? 1 : 0);
    }
    if (VType(m->v) != VInt) {
        defer { VMArgsRestore(vm); }
        return Errorf("int", "expected integer, but got %+q", VTypeName(m->v));
    }
    return NoError;
}

static Error toInt(void *self, VM *vm, i32 inLen) {
    Error err = fromInt(self, vm, inLen);
    if (err.tab) {
        return err;
    }

    MemValue *m = &IDX(vm->argstack, 0);
    Bytes buf = LOCAL(Bytes, 128);
    SHOULD_PASS(FormatI64(MkIface(FixedBytesWriter, &buf), F(), m->v._int.i));
    m->v = MkStr(vm->zone, BytesToStr(buf));
    return NoError;
}

IMPLEMENT_CUSTOM(Cmd, FromSingleIntCmd, Empty)
    .RunStack = fromInt,
END_IMPLEMENT

IMPLEMENT_CUSTOM(Cmd, ToSingleIntCmd, Empty)
    .RunStack = toInt,
END_IMPLEMENT

IMPLEMENT_CUSTOM(FmtCmd, IntFmtCmd, Empty)
    .From = fromInt,
    .To = toInt,
END_IMPLEMENT
