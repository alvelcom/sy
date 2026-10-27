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

OptMapper NewHashMapOpts = {
    .name = S("new hashmap"),
    .frame = { 1, 0 },
    .cmd = { &newHashMapCmd },
    .shortOpts = CONST_SLICE(OptKVs, {
        .name = S("c"),
        .dst.fmt = S("int"),
        .dst.fmtCmd = INT_FMT,
        .dst.varLoc = MkLocalVarLoc(0),
        .dst.summary = S("allocate enough space to hold this many items")
    }),
    .longOpts = CONST_SLICE(OptKVs, {
        .name = S("capacity"),
        .dst.fmt = S("int"),
        .dst.fmtCmd = INT_FMT,
        .dst.varLoc = MkLocalVarLoc(0),
        .dst.summary = S("allocate enough space to hold this many items")
    }),
};

