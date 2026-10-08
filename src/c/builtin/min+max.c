// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"

#include "vm/command.h"

static Error minStreamRun(bool isMax, VM *vm) {
    Value out = {};

    for (;;) {
        Value v = NextLine(vm->zone, vm->in);
        Error err = AS(v, Error);
        if (err.tab && ErrEq(err, ErrEOF)) {
            break;
        } else if (err.tab) {
            VRelease(out);
            return err;
        }

        if ((VCompare(out, v) > 0) ^ (i8)isMax) {
            VRelease(out);
            out = v;
        } else {
            VRelease(v);
        }
    }

    return SinkPut(&vm->out, out);
}

static Error minOrMaxRun(void *self, VM *vm) {
    defer { VMArgsRestore(vm); }

    bool isMax = *(bool *)self;

    ExValues args = vm->argstack;
    i32 len = ExValuesLen(args);
    if (len == 0) {
        return minStreamRun(isMax, vm);
    }

    Value out = {};
    i32 i = 0;
    for (
        ExIter it = ExIterRBegin(args);
        ExIterIsValid(args, it);
        i++, ExIterRNext(args, &it)
    ) {
        Value cur = ExIterTake(args, it);
        if (i == 0) {
            out = cur;
            continue;
        }

        if ((VCompare(out, cur) > 0) ^ (i8)isMax) {
            VRelease(out);
            out = cur;
        } else {
            VRelease(cur);
        }
    }

    return SinkPut(&vm->out, out);
}

TYPE_INFO_EMPTY_IFACE(MinMaxCmd);
IMPLEMENT_CUSTOM(Cmd, MinMaxCmd, bool)
    .selfTI = &MinMaxCmdEmptyTI,
    .Run = minOrMaxRun,
END_IMPLEMENT

