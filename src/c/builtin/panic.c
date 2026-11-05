// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/defer.h"
#include "core/reflection.h"

#include "vm/command.h"
#include "vm/type_error.h"

static Error panicRun(void *, VM *vm) {
    ExValues args = vm->argstack;
    defer { VMArgsRestore(vm); }

    if (args.len == 0) {
        return MkVMError(vm, "panic");
    }

    Bytes buf = {};
    defer { free(buf.a); }
    Writer w = MkIface(BytesWriter, &buf);

    TRY(FPutLit("panic: ", w));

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
        Value v = ExIterTake(args, it);
        defer { VRelease(v); }
        TRY(VTermWrite(v, w));
    }

    return MkVMError(vm, BytesToStr(buf));
}

const OptMapper PanicOpts = {
    .name = S("panic"),
    .summary = S("throw an error"),
    .frame = { -1, 0 },
    .chain.cmd = MkFuncEx(Cmd, panicRun, Empty, NULL),
    .chain.elipsis = &(ArgDst){ .name = S("msg") },
    .leaveElipsis = true,
};
