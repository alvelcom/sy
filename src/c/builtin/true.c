// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"

#include "vm/command.h"

static Error true_(void *self, VM *vm) {
    defer { VMArgsRestore(vm); }

    if (vm->argstack.len > 0) {
        return Errorf("args", "`true` expects no arguments");
    }

    return SinkPut(&vm->out, MkBool(true));
}

static Error trueStack(void *self, VM *vm, i32 inLen) {
    if (inLen > 0) {
        VMArgsRestore(vm);
        return Errorf("args", "`true` expects no input");
    }
    if (vm->argstack.len > 0) {
        VMArgsRestore(vm);
        return Errorf("args", "`true` expects no arguments");
    }

    VMArgsReserve(vm, 1);
    vm->argstack.a[0].v = MkBool(true);
    return NoError;
}

TYPE_INFO_EMPTY_IFACE(TrueCmd);
IMPLEMENT_PROTO(Cmd, TrueCmd, Empty);
IMPLEMENT_CUSTOM(Cmd, TrueCmd, Empty)
    .selfTI = &TrueCmdEmptyTI,
    .Run = true_,
    .RunStack = trueStack,
END_IMPLEMENT
