// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"
#include "core/bytes.h"

#include "vm/command.h"

#include "builtin/formatters.h"

static Error strReplace(void *self, VM *vm) {
    defer { VMLeave(vm); }

    Str old = VStrRef(&vm->stack.a[0].v);
    Str rep = VStrRef(&vm->stack.a[1].v);
    Str str = VStrRef(&vm->stack.a[2].v);
    if (old.len == 0) {
        return Errorf("replace", "can't replace an empty string");
    }

    Bytes out = ZBytes(vm->zone, str.len);
    isize offset = 0;
    for (;;) {
        isize idx = StrIndex(SUBSLICE(str, offset, str.len), old);
        if (idx == -1) {
            break;
        }
        BytesWrite(&out, StrToBytes(SUBSLICE(str, offset, offset + idx)));
        BytesWrite(&out, StrToBytes(rep));
        offset += idx + rep.len;
    }
    BytesWrite(&out, StrToBytes(SUBSLICE(str, offset, str.len)));
    return SinkPut(&vm->out, MkStrFromBytes(out));
}


TYPE_INFO_EMPTY_IFACE(StrReplaceCmd);
IMPLEMENT_CUSTOM(Cmd, strReplaceCmd, Empty)
    .selfTI = &StrReplaceCmdEmptyTI,
    .Run = strReplace,
END_IMPLEMENT

OptMapper StrReplaceOpts = {
    .name = S("str replace"),
    .summary = S("replace substring with a new one"),
    .frame = { 3, 0 },
    .cmd = { &strReplaceCmd },
    .groups = CONST_SLICE(ArgGroups, {
        .head = CONST_SLICE(ArgDsts,
            { .varLoc = MkLocalVarLoc(0), .fmt=S("str"), .fmtCmd = STR_FMT, .name = S("old") },
            { .varLoc = MkLocalVarLoc(1), .fmt=S("str"), .fmtCmd = STR_FMT, .name = S("new") },
            { .varLoc = MkLocalVarLoc(2), .fmt=S("str"), .fmtCmd = STR_FMT, .name = S("str") },
         ),
    }),
};
