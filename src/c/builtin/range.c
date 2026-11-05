// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"

#include "vm/command.h"
#include "vm/type_error.h"

#include "builtin/formatters.h"

static Value range(VM *vm, MemValues args, Error *err) {
    assert(args.len == 3);

    i64 begin;
    i64 end;
    i64 step;
    if (VType(args.a[2].v) != VNull) {
        assert(VType(args.a[0].v) == VInt);
        assert(VType(args.a[1].v) == VInt);
        assert(VType(args.a[2].v) == VInt);
        begin = args.a[0].v._int.i;
        end = args.a[1].v._int.i;
        step = args.a[2].v._int.i;
    } else if (VType(args.a[1].v) != VNull) {
        assert(VType(args.a[0].v) == VInt);
        assert(VType(args.a[1].v) == VInt);
        begin = args.a[0].v._int.i;
        end = args.a[1].v._int.i;
        step = 1;
    } else {
        assert(VType(args.a[0].v) == VInt);
        begin = 0;
        end = args.a[0].v._int.i;
        step = 1;
    }

    if (step == 0) {
        *err = MkVMError(vm, "step can't be zero");
        return MkNull;
    }
    return MkIntRange(vm->zone, begin, end, step);
}

static Error rangePipe(void *self, VM *vm) {
    defer { VMLeave(vm); }

    Error err = {};
    Value out = range(vm, vm->stack, &err);
    if (err.tab) {
        VRelease(out);
        return err;
    }

    return SinkPut(&vm->out, out);
}

static Error rangeStack(void *self, VM *vm, i32 inLen) {
    defer { VMLeave(vm); }

    if (inLen == 0) {
        VMArgsRestore(vm);
        return MkVMError(vm, "range expects no input");
    }

    Error err = {};
    Value out = range(vm, vm->stack, &err);
    if (err.tab) {
        VRelease(out);
        VMArgsRestore(vm);
        return err;
    }

    VMArgsReserve(vm, 1);
    vm->argstack.a[0].v = out;

    return NoError;
}

TYPE_INFO_EMPTY_IFACE(RangeCmd);
IMPLEMENT_CUSTOM(Cmd, rangeCmd, Empty)
    .selfTI = &RangeCmdEmptyTI,
    .Run = rangePipe,
    .RunStack = rangeStack,
END_IMPLEMENT

OptMapper RangeOpts = {
    .name = S("range"),
    .summary = S("go through all numbers in a range"),
    .frame = { 3, 0 },
    .chain.cmd = { &rangeCmd },
    .chain.head = CONST_SLICE(ArgDsts,
        { .varLoc = MkLocalVarLoc(0), .fmt = S("int"), .fmtCmd = INT_FMT, .name = S("end") }
     ),
    .chain.onMoreArguments = &(OptMapperChain){
        .cmd = { &rangeCmd },

        .fake = CONST_SLICE(ArgDsts,
            { .fmt = S("int"), .name = S("begin") }
        ),
        .head = CONST_SLICE(ArgDsts,
            { .varLoc = MkLocalVarLoc(1), .fmt = S("int"), .fmtCmd = INT_FMT, .name = S("end") }
        ),
        .optional = CONST_SLICE(ArgDsts,
            { .varLoc = MkLocalVarLoc(2), .fmt = S("int"), .fmtCmd = INT_FMT, .name = S("step") }
        ),
    },
};
