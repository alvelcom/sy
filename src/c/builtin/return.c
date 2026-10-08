// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/defer.h"
#include "core/reflection.h"

#include "vm/command.h"

static Error returnRun(void *, VM *vm) {
    defer { VMArgsRestore(vm); }
    if (vm->argstack.len > 0) {
        return Errorf("return", "return expects no arguments");
    }

    return MkReturn;
}

TYPE_INFO_EMPTY_IFACE(ReturnCmd);
IMPLEMENT_CUSTOM(Cmd, ReturnCmd, Empty)
    .selfTI = &ReturnCmdEmptyTI,
    .Run = returnRun,
END_IMPLEMENT
