// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"

#include "vm/command.h"

#include "builtin/formatters.h"

static Error strHasSuffix(void *self, VM *vm) {
    defer { VMLeave(vm); }

    Str suffix = VStrRef(&vm->stack.a[0].v);
    Str str    = VStrRef(&vm->stack.a[1].v);
    return SinkPut(&vm->out, MkBool(StrHasSuffix(str, suffix)));
}

TYPE_INFO_EMPTY_IFACE(StrHasSuffixCmd);
IMPLEMENT_CUSTOM(Cmd, strHasSuffixCmd, Empty)
    .selfTI = &StrHasSuffixCmdEmptyTI,
    .Run = strHasSuffix,
END_IMPLEMENT

OptMapper StrHasSuffixOpts = {
    .name = S("str has-suffix"),
    .summary = S("whether string ends with the suffix"),
    .frame = { 2, 0 },
    .cmd = { &strHasSuffixCmd },
    .groups = CONST_SLICE(ArgGroups, {
        .head = CONST_SLICE(ArgDsts,
            { .varLoc = MkLocalVarLoc(0), .fmt=S("str"), .fmtCmd = STR_FMT, .name = S("suffix") },
            { .varLoc = MkLocalVarLoc(1), .fmt=S("str"), .fmtCmd = STR_FMT, .name = S("str") }
         )
    }),
};
