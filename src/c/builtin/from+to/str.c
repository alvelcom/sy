// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "vm/command.h"

static Error mustBeStr(void *, VM *vm, i32 inLen) {
    MemValue *m = &IDX(vm->argstack, 0);
    if (!VIsStr(m->v)) {
        VMArgsRestore(vm);
        return Errorf("str", "expected string, but got %s", VTypeName(m->v));
    }

    return NoError;
}

IMPLEMENT_CUSTOM(Cmd, FromSingleStrCmd, Empty)
    .RunStack = mustBeStr,
END_IMPLEMENT
IMPLEMENT_CUSTOM(Cmd, ToSingleStrCmd, Empty)
    .RunStack = mustBeStr,
END_IMPLEMENT
IMPLEMENT_CUSTOM(FmtCmd, StrFmtCmd, Empty)
    .From = mustBeStr,
    .To = mustBeStr,
END_IMPLEMENT
