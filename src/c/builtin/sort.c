// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "vm/command.h"

#include "core/reflection.h"

static Error sortRun(void *self, VM *vm) {
    struct VCompareBy cmp = { .vm = vm };
    defer {
        MCleanAll(V2Ms(cmp.pathes));
        free(cmp.pathes.a);
    }

    for (i32 i = 0; i < vm->argstack.len; i++) {
        Value cur = MTake(&REV(vm->argstack, i));
        if (VIsAccessor(cur)) {
            APPEND(cmp.pathes, cur);
        } else {
            VRelease(cur);
        }
    }
    VMArgsRestore(vm);

    Values list = ZValues(vm->zone, 3);
    for (;;) {
        Value v = NextLine(vm->zone, vm->in);
        Error err = AS(v, Error);
        if (err.tab && ErrEq(err, ErrEOF)) {
            break;
        } else if (err.tab) {
            MCleanAll(V2Ms(list));
            return err;
        }

        APPEND(list, v);
    }

    Values toSort = SUBSLICE(list, 1, list.len);
    if (cmp.pathes.len == 0) {
        QSORT(toSort, VCmp, NULL);
    } else {
        QSORT(toSort, VCmpBy, &cmp);
    }

    return SinkPutBatch(&vm->out, MkListFromValues(list));
}

TYPE_INFO_EMPTY_IFACE(SortCmd);
IMPLEMENT_PROTO(Cmd, SortCmd, Empty);
IMPLEMENT_CUSTOM(Cmd, SortCmd, Empty)
    .selfTI = &SortCmdEmptyTI,
    .Run = sortRun,
END_IMPLEMENT
