// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"

#include "vm/command.h"

#include "builtin/formatters.h"

static Error strHasPrefix(void *self, VM *vm) {
    defer { VMLeave(vm); }

    Str prefix = VStrRef(&vm->stack.a[0].v);
    Str str    = VStrRef(&vm->stack.a[1].v);
    return SinkPut(&vm->out, MkBool(StrHasPrefix(str, prefix)));
}

TYPE_INFO_EMPTY_IFACE(StrHasPrefixCmd);
IMPLEMENT_CUSTOM(Cmd, strHasPrefixCmd, Empty)
    .selfTI = &StrHasPrefixCmdEmptyTI,
    .Run = strHasPrefix,
END_IMPLEMENT

OptMapper StrHasPrefixOpts = {
    .name = S("str has-prefix"),
    .summary = S("whether string begins with the prefix"),
    .frame = { 2, 0 },
    .cmd = { &strHasPrefixCmd },
    .groups = CONST_SLICE(ArgGroups, {
        .head = CONST_SLICE(ArgDsts,
            { .varLoc = MkLocalVarLoc(0), .fmt=S("str"), .fmtCmd = STR_FMT, .name = S("prefix") },
            { .varLoc = MkLocalVarLoc(1), .fmt=S("str"), .fmtCmd = STR_FMT, .name = S("str") }
         ),
    }),
};
