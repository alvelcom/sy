// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/defer.h"
#include "core/reflection.h"

#include "vm/command.h"
#include "vm/type_error.h"

static Error list(void *self, VM *vm) {
    ExValues args = vm->argstack;
    i32 len = ExValuesLen(args);
    defer { VMArgsRestore(vm); }

    Values out = ZValues(vm->zone, len + 1);
    for (
        ExIter it = ExIterRBegin(args);
        ExIterIsValid(args, it);
        ExIterRNext(args, &it)
    ) {
        Value v = ExIterTake(args, it);
        Error err = AS(v, Error);
        if (unlikely(err.tab)) {
            VRelease(MkListFromValues(out));
            return MkVMError(vm, err);
        }
        ZVALUES_APPEND(vm->zone, out, VUnBorrow(v));
    }

    return SinkPut(&vm->out, MkListFromValues(out));
}

const OptMapper ListOpts = {
    .name = S("list"),
    .summary = S("create a list from arguments"),
    .frame = { -1, 0 },
    .chain.cmd = MkFuncEx(Cmd, list, Empty, NULL),
    .chain.elipsis = &(ArgDst){ .name = S("item") },
    .leaveElipsis = true,
};
