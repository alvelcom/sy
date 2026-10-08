// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/defer.h"
#include "core/reflection.h"

#include "vm/command.h"

#include "builtin/formatters.h"

static Error breakRun(void *, VM *vm) {
    defer { VMLeave(vm); }

    if (VZero(vm->stack.a[0].v)) {
        return MkBreak(0);
    }

    isize level = vm->stack.a[0].v._int.i;
    if (level < 0 || level > 1024) {
        return Errorf("break", "can't break from %zd loops", level);
    }
    
    return MkBreak(level);
}

TYPE_INFO_EMPTY_IFACE(BreakCmd);
IMPLEMENT_CUSTOM(Cmd, breakCmd, Empty)
    .selfTI = &BreakCmdEmptyTI,
    .Run = breakRun,
END_IMPLEMENT

OptMapper BreakOpts = {
    .name = S("break"),
    .description = S("break a loop"),
    .frame = { 1, 0 },
    .cmd = { &breakCmd },
    .groups = CONST_SLICE(ArgGroups, {
        .optional = CONST_SLICE(ArgDsts,
            { .varLoc = MkLocalVarLoc(0), .fmt=S("int"), .fmtCmd = INT_FMT }
         ),
    }),
};
