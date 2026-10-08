// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"

#include "vm/command.h"

static Error null_(void *self, VM *vm) {
    defer { VMArgsRestore(vm); }

    if (vm->argstack.len > 0) {
        return Errorf("args", "`null` expects no arguments");
    }

    return SinkPut(&vm->out, MkNull);
}

static Error nullStack(void *self, VM *vm, i32 inLen) {
    if (inLen > 0) {
        VMArgsRestore(vm);
        return Errorf("args", "`null` expects no input");
    }
    if (vm->argstack.len > 0) {
        VMArgsRestore(vm);
        return Errorf("args", "`null` expects no arguments");
    }

    VMArgsReserve(vm, 1);
    vm->argstack.a[0].v = MkNull;
    return NoError;
}

TYPE_INFO_EMPTY_IFACE(NullCmd);
IMPLEMENT_PROTO(Cmd, NullCmd, Empty);
IMPLEMENT_CUSTOM(Cmd, NullCmd, Empty)
    .selfTI = &NullCmdEmptyTI,
    .Run = null_,
    .RunStack = nullStack,
END_IMPLEMENT
