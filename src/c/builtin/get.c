// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/defer.h"
#include "core/reflection.h"

#include "vm/command.h"

static Error get(void *, VM *vm) {
    Value value = SourceNext(vm->zone, &vm->in);
    TRY(AS(value, Error));
    return SinkPut(&vm->out, value);
}

const OptMapper GetOpts = {
    .name = S("get"),
    .summary = S("get values from the input stream"),
    .frame = { -1, 0 },
    .chain.cmd = MkFuncEx(Cmd, get, Empty, NULL),
};
