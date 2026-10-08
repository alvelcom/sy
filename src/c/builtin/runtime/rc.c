// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/defer.h"
#include "core/reflection.h"

#include "vm/command.h"

static Error rcRun(void *, VM *vm) {
    ExValues args = vm->argstack;
    defer { VMArgsRestore(vm); }

    if (args.len != 1) {
        return Errorf("rc", "runtime rc: exactly one argument expected");
    }
    Stored *s = VStored(args.a[0].v);
    i32 rc = 0;
    if (s != NULL) {
        rc = s->refCounter;
    }
    return SinkPut(&vm->out, MkInt(rc));
}

TYPE_INFO_EMPTY_IFACE(RuntimeRCCmd);
IMPLEMENT_CUSTOM(Cmd, RuntimeRCCmd, Empty)
    .selfTI = &RuntimeRCCmdEmptyTI,
    .Run = rcRun,
END_IMPLEMENT
