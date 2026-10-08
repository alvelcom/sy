// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"

#include "vm/command.h"

static Error helpRun(void *, VM *vm) {
    defer { VMArgsRestore(vm); }

    Writer w = MkIface(SinkWriter, &vm->out);
    return FPrintf(w,
        "This is a syshell, documentation available at https://syshell.org/\n"
    );
}

TYPE_INFO_EMPTY_IFACE(HelpCmd);
IMPLEMENT_CUSTOM(Cmd, HelpCmd, Empty)
    .selfTI = &HelpCmdEmptyTI,
    .Run = helpRun,
END_IMPLEMENT
