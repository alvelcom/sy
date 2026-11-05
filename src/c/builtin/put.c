// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/defer.h"
#include "core/reflection.h"

#include "vm/command.h"

static Error putRun(void *, VM *vm) {
    ExValues args = vm->argstack;
    defer { VMArgsRestore(vm); }

    for (isize i = args.len - 1; i >= 0; i--) {
        if (i > 0 && VType(args.a[i - 1].v) == VExpand) {
            TRY(SinkPutBatch(&vm->out, MTake(&args.a[i])));
            i--;
            MClean(&args.a[i]);
        } else {
            TRY(SinkPut(&vm->out, MTake(&args.a[i])));
        }
    }

    return NoError;
}

const OptMapper PutOpts = {
    .name = S("put"),
    .summary = S("put values to the output stream"),
    .frame = { -1, 0 },
    .chain.cmd = MkFuncEx(Cmd, putRun, Empty, NULL),
    .chain.elipsis = &(ArgDst){ .name = S("value") },
    .leaveElipsis = true,
};
