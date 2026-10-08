// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"
#include "core/hash.h"

#include "vm/command.h"

#define FIXED_SEED (u128){ 0xc4cb3db88535deb8, 0x2f061aacfab995fe }

static Error hashStreamRun(VM *vm) {
    u128 hash = FIXED_SEED;

    for (;;) {
        Value v = NextLine(vm->zone, vm->in);
        Error err = AS(v, Error);
        if (err.tab && ErrEq(err, ErrEOF)) {
            break;
        } else if (err.tab) {
            return err;
        }
        defer { VRelease(v); }

        hash = VTypeTab(v)->Hash(v, hash);
    }

    return SinkPut(&vm->out, MkInt(hash.low &~ ((u64)1 << 63)));
}

static Error hashRun(void *self, VM *vm) {
    defer { VMArgsRestore(vm); }

    ExValues args = vm->argstack;
    i32 len = ExValuesLen(args);
    if (len == 0) {
        return hashStreamRun(vm);
    }

    u128 hash = FIXED_SEED;
    for (
        ExIter it = ExIterRBegin(args);
        ExIterIsValid(args, it);
        ExIterRNext(args, &it)
    ) {
        Value cur = ExIterBorrow(args, it);
        hash = VTypeTab(cur)->Hash(cur, hash);
    }

    return SinkPut(&vm->out, MkInt(hash.low &~ ((u64)1 << 63)));
}

TYPE_INFO_EMPTY_IFACE(HashCmd);
IMPLEMENT_CUSTOM(Cmd, HashCmd, bool)
    .selfTI = &HashCmdEmptyTI,
    .Run = hashRun,
END_IMPLEMENT

