// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/defer.h"
#include "core/reflection.h"

#include "vm/command.h"

#include "builtin/formatters.h"

static Error continueRun(void *, VM *vm) {
    defer { VMLeave(vm); }

    if (VZero(vm->stack.a[0].v)) {
        return MkContinue(0);
    }

    isize level = vm->stack.a[0].v._int.i;
    if (level < 0 || level > 1024) {
        return Errorf("continue", "can't continue %zd-rd loop", level);
    }
    
    return MkContinue(level);
}

TYPE_INFO_EMPTY_IFACE(ContinueCmd);
IMPLEMENT_CUSTOM(Cmd, continueCmd, Empty)
    .selfTI = &ContinueCmdEmptyTI,
    .Run = continueRun,
END_IMPLEMENT

OptMapper ContinueOpts = {
    .name = S("continue"),
    .description = S("continue a loop"),
    .frame = { 1, 0 },
    .cmd = { &continueCmd },
    .groups = CONST_SLICE(ArgGroups, {
        .optional = CONST_SLICE(ArgDsts,
            { .varLoc = MkLocalVarLoc(0), .fmt=S("int"), .fmtCmd = INT_FMT }
         ),
    }),
};
