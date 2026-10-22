// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/bufread.h"

#include "vm/command.h"

static Error from(void *self, VM *vm, i32 inLen) {
    assert(inLen == 1);
    assert(vm->argstack.len == 1);

    MemValue *m = &IDX(vm->argstack, 0);
    if (VIsStr(m->v)) {
        char scratch[256];
        T2(Reader, Freer) ret = ValueToReader(MTake(m), sizeof(scratch), scratch);
        defer { FREE(ret._2); }
        Error err = {};
        f64 num = ParseF64(ret._1, &err);
        if (!err.tab) {
            err = ErrWrapf(ReaderMustEnd(ret._1), "can't parse number");
        }
        if (err.tab) {
            VMArgsRestore(vm);
            return err;
        }
        
        m->v = MkFloat(num);
    }
    if (VType(m->v) == VInt) {
        m->v = MkFloat(m->v._int.i);
    }
    if (VType(m->v) != VFloat) {
        defer { VMArgsRestore(vm); }
        return Errorf("int", "expected number, but got %+q", VTypeName(m->v));
    }
    return NoError;
}

static Error to(void *self, VM *vm, i32 inLen) {
    Error err = from(self, vm, inLen);
    if (err.tab) {
        return err;
    }

    MemValue *m = &IDX(vm->argstack, 0);
    Bytes buf = LOCAL(Bytes, 128);
    TRY(FormatF64(MkIface(FixedBytesWriter, &buf), F(), m->v._float.f));
    m->v = MkStr(vm->zone, BytesToStr(buf));
    return NoError;
}

IMPLEMENT_CUSTOM(Cmd, FromSingleFloatCmd, Empty)
    .RunStack = from,
END_IMPLEMENT

IMPLEMENT_CUSTOM(Cmd, ToSingleFloatCmd, Empty)
    .RunStack = to,
END_IMPLEMENT
IMPLEMENT_CUSTOM(FmtCmd, FloatFmtCmd, Empty)
    .From = from,
    .To = to,
END_IMPLEMENT
