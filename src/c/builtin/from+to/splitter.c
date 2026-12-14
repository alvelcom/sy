// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/bytes.h"

#include "vm/command.h"
#include "vm/type_error.h"

typedef struct {
    Zone *zone;
    Str splitBy;
    Bytes current;
    Values out;
} splitState;

static Error splitWrite(void *self, Bytes data, isize *written) {
    splitState *state = self;
    if (state->splitBy.len != 1) {
        NOT_IMPLEMENTED();
    }

    if (written) {
        *written += data.len;
    }
     
    Str s = BytesToStr(data);
    for (isize i = 0; i < s.len; ) {
        Str rest = SUBSLICE(s, i, s.len);
        isize pos = StrIndex(rest, state->splitBy);
        if (pos == -1) {
            BytesWrite(&state->current, StrToBytes(rest));
            return NoError;
        }

        BytesWrite(&state->current, StrToBytes(SUBSLICE(rest, 0, pos)));
        APPEND(state->out, MkStrFromBytes(state->current));
        state->current = ZBytes(state->zone, 0);
        i += pos + state->splitBy.len;
        if (i == s.len) {
            return NoError;
        }
    }
    
    PANICF("not reachable");
}

static Error split(void *self, VM *vm, i32 inLen) {
    assert(inLen == 1);
    assert(vm->argstack.len == 1);

    if (VType(LAST(vm->argstack).v) == VList) {
        return NoError;
    }

    Value v = MTake(&IDX(vm->argstack, 0));
    defer { VRelease(v); }

    if (!VIsStr(v)) {
        VMArgsRestore(vm);
        return MkVMError(
            vm, "can't split ", VTypeName(v), ", a string is expected"
        );
    }

    splitState state = {
        .zone = vm->zone,
        .splitBy = *(Str *)self,
        .current = ZBytes(vm->zone, 0),
        .out = ZValues(vm->zone, 3),
    };

    char buf[64] ALIGN16;
    struct BufferedWriter bio = {
        .buf = { buf, 0, sizeof(buf) },
        .w = MkFunc(DirectWriter, splitWrite, &state),
    };
    Error err = VStrRawWrite(v, MkIface(BufferedWriter, &bio));
    err = ErrJoin(err, BufferedWriter.Flush(&bio));

    ZVALUES_APPEND(vm->zone, state.out, MkStrFromBytes(state.current));
    vm->argstack.a[0].v = MkListFromValues(state.out);
    if (err.tab) {
        VMArgsRestore(vm);
        return err;
    }
    return NoError;
}

typedef struct {
    Bytes buf;
    Bytes joiner;
    bool first;
} joinState;

static Error joinWrite(void *self, Value CONSUME v) {
    joinState *state = self;
    defer { VRelease(v); }

    if (!state->first) {
        BytesWrite(&state->buf, state->joiner);
    } else {
        state->first = false;
    }

    return VTermWrite(v, MkIface(BytesWriter, &state->buf));
}

static Error join(void *self, VM *vm, i32 inLen) {
    Str joiner = *(Str *)self;

    if (VIsStr(LAST(vm->argstack).v)) {
        return NoError;
    }

    joinState state = {
        .buf = ZBytes(vm->zone, 0),
        .joiner = StrToBytes(joiner),
        .first = true,
    };

    Value v = MTake(&IDX(vm->argstack, 0));
    Error err = VIterate(v, MkFunc(ValueIterator, joinWrite, &state));
    vm->argstack.a[0].v = MkStrFromBytes(state.buf);
    if (err.tab) {
        VMArgsRestore(vm);
        return err;
    }
    return NoError;
}

IMPLEMENT_CUSTOM(Cmd, FromSingleSplitterCmd, Str)
    .RunStack = split,
END_IMPLEMENT

IMPLEMENT_CUSTOM(Cmd, ToSingleSplitterCmd, Str)
    .RunStack = join,
END_IMPLEMENT
