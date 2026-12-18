// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"
#include "core/hash.h"

#include "vm/command.h"

#define FIXED_SEED (u128){ 0xc4cb3db88535deb8, 0x2f061aacfab995fe }

static Value mkHash(u128 hash) {
    Value result = MkInt(hash.low &~ ((u64)1 << 63));
    result._int.fmt.base = VIFHEX;
    result._int.fmt.prefixZeroes = 1 + __builtin_clzll((u64)result._int.i) / 4;
    return result;
}

static Error hashStreamRun(void *, VM *vm) {
    defer { VMArgsRestore(vm); }
    u128 hash = FIXED_SEED;

    for (;;) {
        Value v = SourceNext(vm->zone, &vm->in);
        Error err = AS(v, Error);
        if (err.tab && ErrEq(err, ErrEOF)) {
            break;
        } else if (err.tab) {
            return err;
        }
        defer { VRelease(v); }

        hash = VTypeTab(v)->Hash(v, hash);
    }

    return SinkPut(&vm->out, mkHash(hash));
}

static Error hashRun(void *self, VM *vm) {
    defer { VMArgsRestore(vm); }

    u128 hash = FIXED_SEED;
    ExValues args = vm->argstack;
    for (
        ExIter it = ExIterRBegin(args);
        ExIterIsValid(args, it);
        ExIterRNext(args, &it)
    ) {
        Value cur = ExIterBorrow(args, it);
        hash = VTypeTab(cur)->Hash(cur, hash);
    }

    return SinkPut(&vm->out, mkHash(hash));
}

const OptMapper HashOpts = {
    .name = S("hash"),
    .summary = S("hash values"),
    .frame = { -1, 0 },
    .chain.cmd = MkFuncEx(Cmd, hashStreamRun, Empty, NULL),
    .chain.onMoreArguments = &(OptMapperChain){
        .cmd = MkFuncEx(Cmd, hashRun, Empty, NULL),
        .fake = CONST_SLICE(ArgDsts,
            { .name = S("arg") },
         ),
        .elipsis = &(ArgDst){ .name = S("arg") },
    },
    .leaveElipsis = true,
};
