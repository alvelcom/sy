// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/bytes.h"

#include "vm/command.h"
#include "vm/type_error.h"

static Error appendRune(void *self, Bytes data, isize *written) {
    Values *out = self;

    for (isize i = 0; i < data.len; ) {
        isize oldI = i;
        StrNextRune(BytesToStr(data), &i);

        APPEND(*out, MkStr(NULL, BytesToStr(SUBSLICE(data, oldI, i))));
    }

    if (written) {
        *written += data.len;
    }

    return NoError;
}

static Error from(void *self, VM *vm, i32 inLen) {
    assert(inLen == 1);
    assert(vm->argstack.len == 1);

    Value v = MTake(&IDX(vm->argstack, 0));
    defer { VRelease(v); }

    if (!VIsStr(v)) {
        VMArgsRestore(vm);
        return MkVMError(
            vm, "can't convert ", VTypeName(v), " to runes, string is expected"
        );
    }

    Values out = ZValues(vm->zone, 3);

    char buf[64] ALIGN16;
    struct BufferedWriter bio = {
        .buf = { buf, 0, sizeof(buf) },
        .w = MkFunc(DirectWriter, appendRune, &out),
    };
    Error err = VStrRawWrite(v, MkIface(BufferedWriter, &bio));
    err = ErrJoin(err, BufferedWriter.Flush(&bio));
    vm->argstack.a[0].v = MkListFromValues(out);
    if (err.tab) {
        VMArgsRestore(vm);
        return err;
    }
    return NoError;
}

static Error joinRune(void *self, Value CONSUME v) {
    Bytes *out = self;
    defer { VRelease(v); }
    Str s = VStrRef(&v);
    BytesWrite(out, StrToBytes(s));
    return NoError;
}

static Error to(void *self, VM *vm, i32 inLen) {
    assert(inLen == 1);
    assert(vm->argstack.len == 1);
    
    Value v = MTake(&IDX(vm->argstack, 0));
    Bytes buf = ZBytes(vm->zone, VLen(v));
    Error err = VIterate(v, MkFunc(ValueIterator, joinRune, &buf));
    vm->argstack.a[0].v = MkStrFromBytes(buf);
    if (err.tab) {
        VMArgsRestore(vm);
        return err;
    }
    return NoError;
}

IMPLEMENT_CUSTOM(Cmd, FromSingleRunesCmd, Empty)
    .RunStack = from,
END_IMPLEMENT

IMPLEMENT_CUSTOM(Cmd, ToSingleRunesCmd, Empty)
    .RunStack = to,
END_IMPLEMENT
