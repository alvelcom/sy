// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"

#include "vm/command.h"

static Error nowRun(void *self, VM *vm) {
    return SinkPut(&vm->out, MkNow(&LocalTimeZone));
}

const OptMapper NowOpts = {
    .name = S("now"),
    .summary = S("return current datetime"),
    .frame = { -1, 0 },
    .chain.cmd = MkFuncEx(Cmd, nowRun, Empty, NULL),
};
