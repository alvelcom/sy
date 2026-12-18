// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"

#include "vm/command.h"

static Error minStreamRun(void *self, VM *vm) {
    defer { VMArgsRestore(vm); }

    bool isMax = *(bool *)self;

    Value out = {};
    bool first = true;
    for (;;) {
        Value v = SourceNext(vm->zone, &vm->in);
        Error err = AS(v, Error);
        if (err.tab && ErrEq(err, ErrEOF)) {
            break;
        } else if (err.tab) {
            VRelease(out);
            return err;
        }

        if (first) {
            first = false;
            out = v;
        } else if ((VCompare(out, v) > 0) ^ (i8)isMax) {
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

static const bool constTrue = true, constFalse = false;

const OptMapper MinOpts = {
    .name = S("min"),
    .summary = S("return the minimum value"),
    .frame = { -1, 0 },
    .chain.cmd = MkFuncEx(Cmd, minStreamRun, bool, (bool *)&constFalse),
    .chain.onMoreArguments = &(OptMapperChain){
        .cmd = MkFuncEx(Cmd, minOrMaxRun, bool, (bool *)&constFalse),
        .fake = CONST_SLICE(ArgDsts,
            { .name = S("arg") },
         ),
        .elipsis = &(ArgDst){ .name = S("arg") },
    },
    .leaveElipsis = true,
};

const OptMapper MaxOpts = {
    .name = S("max"),
    .summary = S("return the maximum value"),
    .frame = { -1, 0 },
    .chain.cmd = MkFuncEx(Cmd, minStreamRun, bool, (bool *)&constTrue),
    .chain.onMoreArguments = &(OptMapperChain){
        .cmd = MkFuncEx(Cmd, minOrMaxRun, bool, (bool *)&constTrue),
        .fake = CONST_SLICE(ArgDsts,
            { .name = S("arg") },
         ),
        .elipsis = &(ArgDst){ .name = S("arg") },
    },
    .leaveElipsis = true,
};
