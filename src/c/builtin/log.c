// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/defer.h"
#include "core/reflection.h"

#include "vm/command.h"
#include "vm/linebuilder.h"

static Error logRun(void *, VM *vm) {
    ExValues args = vm->argstack;
    defer { VMArgsRestore(vm); }

    if (args.len == 0) {
        return SinkPut(&vm->err, MkIStrLit(""));
    }
    if (args.len == 1 && VIsSingleLineStr(args.a[0].v)) {
        return SinkPut(&vm->err, MTake(&args.a[0]));
    } 

    Writer w = MkIface(SinkWriter, &vm->err);
    defer { WriterFlush(w); }

    bool first = true;
    for (
        ExIter it = ExIterRBegin(args);
        ExIterIsValid(args, it);
        ExIterRNext(args, &it)
    ) {
        if (first) {
            first = false;
        } else {
            FPutLit(" ", w);
        }
        Value v = ExIterBorrow(args, it);
        TRY(VStrRawWrite(v, w));
    }
    TRY(FPutLit("\n", w));

    return NoError;
}

const OptMapper LogOpts = {
    .name = S("list"),
    .summary = S("print message to the error stream"),
    .frame = { -1, 0 },
    .chain.cmd = MkFuncEx(Cmd, logRun, Empty, NULL),
    .chain.elipsis = &(ArgDst){ .name = S("msg") },
    .leaveElipsis = true,
};
