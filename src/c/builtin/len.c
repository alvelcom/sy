// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"

#include "vm/command.h"

#include "builtin/formatters.h"

DEFINE_TUPLE2(isize, bool);
static T2(isize, bool) countReader(Reader br) {
    isize counter = 0;
    bool last = true;
    for (;;) {
        Bytes space = *br.self;
        for (isize i = 0; i < space.len; i++) {
            last = space.a[i] == '\n';
            if (last) {
                counter++;
            }
        }
        *br.self = SHIFT(space, space.len);
        Error err = ICALL(br, Fetch);
        if (err.tab) {
            FREE(err);
            return (T2(isize, bool)){ counter, last };
        }
    }
    PANICF("not reachable");
}

static Error count(void *self, VM *vm) {
    isize counter = 0;
    bool dirtyReader = false;
    for (;;) {
        T2(Value, bool) ret;
        if (vm->in.tab->NextBatch) {
            ret = ICALL(vm->in, NextBatch);
        } else {
            ret._1 = ICALL(vm->in, Next);
            ret._2 = false;
        }
        Error err = AS(ret._1, Error);
        if (err.tab) {
            if (ErrEq(err, ErrEOF)) {
                break;
            }
            return err;
        }
        Reader br = AS(ret._1, Reader);
        if (br.tab) {
            T2(isize, bool) brRet = countReader(br);
            counter += brRet._1;
            dirtyReader = brRet._2;
            continue;
        }
        if (dirtyReader) {
            dirtyReader = false;
            counter += 1;
        }
        if (ret._2) {
            counter += VLen(ret._1);
        } else {
            counter += 1;
        }
        VRelease(ret._1);
    }

    return SinkPut(&vm->out, MkInt(counter));
}

static Error lenRun(void *self, VM *vm) {
    defer { VMArgsRestore(vm); }

    if (vm->argstack.len == 0) {
        return count(self, vm);
    }

    isize sum = 0;
    ExValues args = vm->argstack;
    for (
        ExIter it = ExIterRBegin(args);
        ExIterIsValid(args, it);
        ExIterRNext(args, &it)
    ) {
        Value v = ExIterBorrow(args, it);
        ValueTypeTab *tab = VTypeTab(v);
        if (!VTabHasLen(tab)) {
            return Errorf("len", "type %q doesn't have length", tab->name);
        }
        sum += tab->Len(v);
    }

    return SinkPut(&vm->out, MkInt(sum));
}

TYPE_INFO_EMPTY_IFACE(LenCmd);
IMPLEMENT_CUSTOM(Cmd, LenCmd, Empty)
    .selfTI = &LenCmdEmptyTI,
    .Run = lenRun,
END_IMPLEMENT
