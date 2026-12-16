// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"
#include "core/hash.h"

#include "vm/command.h"

static Error closeRun(void *self, VM *vm) {
    defer { VMLeave(vm); }

    Value resource = MTake(&vm->stack.a[0]);
    ValueTypeTab *tab = VTypeTab(resource);
    if (tab->Close == NULL) {
        VRelease(resource);
        return Errorf("close", "can't close type %s", tab->name);
    }

    return tab->Close(resource);
}

TYPE_INFO_EMPTY_IFACE(CloseCmd);
IMPLEMENT_CUSTOM(Cmd, closeCmd, Empty)
    .selfTI = &CloseCmdEmptyTI,
    .Run = closeRun,
END_IMPLEMENT

const OptMapper CloseOpts = {
    .name = S("close"),
    .summary = S("close a resource"),
    .frame = { 1, 0 },
    .chain.cmd = { &closeCmd },
    .chain.head = CONST_SLICE(ArgDsts,
        { .varLoc = MkLocalVarLoc(0), .name = S("resource") }
     ),
};
