// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/bytes.h"
#include "core/reflection.h"

#include "vm/command.h"

#include "builtin/formatters.h"

static Error strJoin(void *self, VM *vm) {
    defer { VMLeave(vm); }

    Value list = MBorrow(&vm->stack.a[1]);
    isize len = VLen(list);
    if (len == 0) {
        return SinkPut(&vm->out, MkEmptyList);
    }

    Str   sep = VStrRef(&vm->stack.a[0].v);
    Bytes out = ZBytes(vm->zone, len * sep.len);
    Writer w = MkIface(BytesWriter, &out);

    VStrRawWrite(VIndexInt(list, 0), w);
    for (isize i = 1; i < len; i++) {
        BytesWrite(&out, StrToBytes(sep));
        VStrRawWrite(VIndexInt(list, i), w);
    }
    return SinkPut(&vm->out, MkStrFromBytes(out));
}

TYPE_INFO_EMPTY_IFACE(StrJoinCmd);
IMPLEMENT_CUSTOM(Cmd, strJoinCmd, Empty)
    .selfTI = &StrJoinCmdEmptyTI,
    .Run = strJoin,
END_IMPLEMENT

OptMapper StrJoinOpts = {
    .name = S("str join"),
    .summary = S("concat strings with the separator"),
    .frame = { 2, 0 },
    .cmd = { &strJoinCmd },
    .groups = CONST_SLICE(ArgGroups, {
        .head = CONST_SLICE(ArgDsts,
            { .varLoc = MkLocalVarLoc(0), .fmt = S("str"), .fmtCmd = STR_FMT, .name = S("sep")},
         ),
        .elipsis = {
            .varLoc = MkLocalVarLoc(1), .name = S("strs"),
        },
    }),
};
