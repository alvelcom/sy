// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"

#include "vm/command.h"
#include "vm/type_datetime_proto.h"

#include "builtin/formatters.h"

static Error sinceRun(void *self, VM *vm) {
    defer { VMLeave(vm); }

    Value diff = vTimeSub(vm->zone, MkNow(NULL), MTake(&vm->stack.a[0]));
    return SinkPut(&vm->out, diff);
}

TYPE_INFO_EMPTY_IFACE(SinceCmd);
IMPLEMENT_CUSTOM(Cmd, sinceCmd, Empty)
    .selfTI = &SinceCmdEmptyTI,
    .Run = sinceRun,
END_IMPLEMENT

OptMapper SinceOpts = {
    .name = S("since"),
    .description = S("time elapsed since arg"),
    .frame = { 1, 0 },
    .cmd = { &sinceCmd },
    .groups = CONST_SLICE(ArgGroups, {
        .head = CONST_SLICE(ArgDsts,
            { .varLoc = MkLocalVarLoc(0), .fmt = S("time"), .fmtCmd = TIME_FMT }
         ),
    }),
};
