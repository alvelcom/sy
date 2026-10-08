// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"

#include "vm/command.h"

static Error nowRun(void *self, VM *vm) {
    defer { VMArgsRestore(vm); }

    return SinkPut(&vm->out, MkNow(&LocalTimeZone));
}

TYPE_INFO_EMPTY_IFACE(NowCmd);
IMPLEMENT_CUSTOM(Cmd, NowCmd, Empty)
    .selfTI = &NowCmdEmptyTI,
    .Run = nowRun,
END_IMPLEMENT
