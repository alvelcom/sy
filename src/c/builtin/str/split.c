// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"

#include "vm/command.h"
#include "richtext/doc.h"

#include "builtin/formatters.h"

static Error strSplit(void *self, VM *vm) {
    defer { VMLeave(vm); }

    Value in = MBorrow(&vm->stack.a[1]);
    Str sep = VStrRef(&vm->stack.a[0].v);
    Str str = VStrRef(&vm->stack.a[1].v);
    if (sep.len == 0) {
        return Errorf("split", "separator must not be empty");
    }

    Values out = ZValues(vm->zone, 2);
    isize offset = 0;
    for (;;) {
        isize idx = StrIndex(SUBSLICE(str, offset, str.len), sep);
        if (idx == -1) {
            break;
        }
        APPEND(out, VStrSlice(in, offset, offset + idx));
        offset += idx + sep.len;
    }

    APPEND(out, VStrSlice(MTake(&vm->stack.a[1]), offset, str.len));
    return SinkPut(&vm->out, MkListFromValues(out));
}


TYPE_INFO_EMPTY_IFACE(StrSplitCmd);
IMPLEMENT_CUSTOM(Cmd, strSplitCmd, Empty)
    .selfTI = &StrSplitCmdEmptyTI,
    .Run = strSplit,
END_IMPLEMENT

#define DSC \
    "Returns a list of strings.\n"

OptMapper StrSplitOpts = {
    .name = S("str split"),
    .summary = S("slice string by the separator"),
    .description = MkIface(StrDoc, &S(DSC)),
    .frame = { 2, 0 },
    .cmd = { &strSplitCmd },
    .groups = CONST_SLICE(ArgGroups, {
        .head = CONST_SLICE(ArgDsts,
            { .varLoc = MkLocalVarLoc(0), .fmt=S("str"), .fmtCmd = STR_FMT, .name = S("sep") },
            { .varLoc = MkLocalVarLoc(1), .fmt=S("str"), .fmtCmd = STR_FMT, .name = S("str") }
         ),
    }),
};
