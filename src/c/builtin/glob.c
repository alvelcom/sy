// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/defer.h"
#include "core/reflection.h"

#include "vm/command.h"
#include "vm/type_dir_proto.h"

typedef struct {
    VM *vm;
    Error err;
} State;

static bool output(void *self, ZStr file) {
    State *state = self;

    state->err = SinkPut(&state->vm->out, MkStr(state->vm->zone, file));
    return state->err.tab != NULL;
}

static Error glob(void *self, VM *vm) {
    defer { VMArgsRestore(vm); }

    State state = { vm };

    for (;;) {
        Value v = VMArgsPop(vm, 0);
        if (VType(v) == VEnd) {
            break;
        }
        defer { VRelease(v); }
        
        if (!VIsStr(v) && VType(v) != VXStr) {
            return Errorf("glob", "need string, got %s", VTypeName(v));
        }

        Error err = VDirGlob(vm->cwd.v, v, output, &state);
        if (err.tab || state.err.tab) {
            return ErrJoin(err, state.err);
        }
    }
    
    return NoError;
}

const OptMapper GlobOpts = {
    .name = S("glob"),
    .summary = S("find files matching patterns"),
    .frame = { -1, 0 },
    .chain.cmd = MkFuncEx(Cmd, glob, Empty, NULL),
    .chain.elipsis = &(ArgDst){ .name = S("pattern") },
    .leaveElipsis = true,
};
