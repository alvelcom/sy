// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"

#include "richtext/doc.h"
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
    defer { VMLeave(vm); }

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
        DirectReader dr = AS(ret._1, DirectReader);
        struct BufferedReader bufReader = {
            .r = dr,
            .originalBuf = LOCAL(Bytes, 4096),
        };
        if (dr.tab) {
            ret._1 = PackIface(MkIface(BufferedReader, &bufReader));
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
    defer { VMLeave(vm); }

    Value v = MBorrow(&IDX(vm->stack, 0));
    ValueTypeTab *tab = VTypeTab(v);
    if (!VTabHasLen(tab)) {
        return Errorf("len", "type %q doesn't have length", tab->name);
    }

    return SinkPut(&vm->out, MkInt(tab->Len(v)));
}

#define DSC \
    "Take a collection (e.g. list or map) and return it's length.\n\n" \
    "When no arguments is provided, compute how many values (or lines) an input stream has.\n"

const OptMapper LenOpts = {
    .name = S("len"),
    .summary = S("get length"),
    .description = MkIface(StrDoc, &S(DSC)),
    .frame = { 1, 0 },
    .chain.cmd = MkFuncEx(Cmd, count, Empty, NULL),
    .chain.onMoreArguments = &(OptMapperChain){
        .cmd = MkFuncEx(Cmd, lenRun, Empty, NULL),
        .head = CONST_SLICE(ArgDsts,
            { .varLoc = MkLocalVarLoc(0), .name = S("value") },
        ),
    },
};
