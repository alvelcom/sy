// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"
#include "core/bytes.h"

#include "vm/command.h"

#include "builtin/formatters.h"

static Error concat(void *self, VM *vm) {
    defer { VMLeave(vm); }
    Str sep = {};
    if (VIsStr(vm->stack.a[0].v)) {
        sep = VStrRef(&vm->stack.a[0].v);
    }
    Bytes out = ZBytes(vm->zone, 128 - ValueSize);

    for (isize i = 0; ; i++) {
        if (sep.len && i > 0) {
            BytesWrite(&out, StrToBytes(sep));
        }
        Error err = NextLineAppend(vm->zone, vm->in, &out);
        if (err.tab && ErrEq(err, ErrEOF)) {
            break;
        } else if (err.tab) {
            free(out.a);
            return err;
        }
    }

    return SinkPut(&vm->out, MkStrFromBytes(out));
}

TYPE_INFO_EMPTY_IFACE(ConcatCmd);
IMPLEMENT_CUSTOM(Cmd, concatCmd, Empty)
    .selfTI = &ConcatCmdEmptyTI,
    .Run = concat,
END_IMPLEMENT

OptMapper ConcatOpts = {
    .name = S("concat"),
    .summary = S("join strings, optionally with a delimiter"),
    .frame = { 1, 0 },
    .cmd = { &concatCmd },
    .groups = CONST_SLICE(ArgGroups, {
        .optional = CONST_SLICE(ArgDsts,
            { .varLoc = MkLocalVarLoc(0), .fmt=S("str"), .fmtCmd = STR_FMT, .name = S("sep") }
         ),
    }),
};
