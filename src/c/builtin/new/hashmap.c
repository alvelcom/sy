// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"

#include "richtext/doc.h"
#include "vm/command.h"

#include "builtin/formatters.h"

static Error newHashMapRun(void *self, VM *vm) {
    Value cap = MTake(&IDX(vm->stack, 0));
    defer { VRelease(cap); VMLeave(vm); }
    i64 intCap = 64;
    switch (VType(cap)) {
    case VNull:
        break;
    case VInt:
        intCap = cap._int.i;
        if (intCap < 1) {
            return Errorf("opt", "capacity must be positive");
        }
        break;
    default:
        return Errorf("opt", "capacity option must be an integer, not a %s",
            VTypeName(cap));
    }

    Value ret = MkHashMap(vm->zone, intCap);
    return SinkPut(&vm->out, ret);
}

TYPE_INFO_EMPTY_IFACE(NewHashMapCmd);
IMPLEMENT_CUSTOM(Cmd, newHashMapCmd, Empty)
    .selfTI = &NewHashMapCmdEmptyTI,
    .Run = newHashMapRun
END_IMPLEMENT

#define DSC \
    "The standard map keeps the order in which keys are inserted, this one doesn't. " \
    "Both maps have the same underlying implementation, the only difference is that the ordered one requires a bit of extra space for order keeping.\n"

OptMapper NewHashMapOpts = {
    .name = S("new hashmap"),
    .frame = { 1, 0 },
    .summary = S("fast unordered hashmap"),
    .description = MkIfaceUnqual(StrDoc, &S(DSC)),
    .longOpts = CONST_SLICE(OptKVs, {
        .name = S("cap"),
        .dst.fmt = S("int"),
        .dst.fmtCmd = INT_FMT,
        .dst.varLoc = MkLocalVarLoc(0),
        .dst.summary = S("allocate enough space to hold this many items")
    }),
    .chain.cmd = { &newHashMapCmd },
};

