// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"

#include "vm/command.h"

static Error false_(void *self, VM *vm) {
    defer { VMArgsRestore(vm); }

    if (vm->argstack.len > 0) {
        return Errorf("args", "`false` expects no arguments");
    }

    return SinkPut(&vm->out, MkBool(false));
}

static Error falseStack(void *self, VM *vm, i32 inLen) {
    if (inLen > 0) {
        VMArgsRestore(vm);
        return Errorf("args", "`false` expects no input");
    }
    if (vm->argstack.len > 0) {
        VMArgsRestore(vm);
        return Errorf("args", "`false` expects no arguments");
    }

    VMArgsReserve(vm, 1);
    vm->argstack.a[0].v = MkBool(false);
    return NoError;
}

TYPE_INFO_EMPTY_IFACE(FalseCmd);
IMPLEMENT_PROTO(Cmd, FalseCmd, Empty);
IMPLEMENT_CUSTOM(Cmd, FalseCmd, Empty)
    .selfTI = &FalseCmdEmptyTI,
    .Run = false_,
    .RunStack = falseStack,
END_IMPLEMENT
