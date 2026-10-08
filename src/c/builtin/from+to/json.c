// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "vm/command.h"
#include "vm/linebuilder.h"

Error fromSingleJSONRunStack(void *, VM *vm, i32 inLen) {
    assert(inLen == 1);
    assert(vm->argstack.len == 1);

    Value tmp = MBorrow(&vm->argstack.a[0]);
    switch (VType(tmp)) {
    default:
        return Errorf("json", "can't convert %q from JSON", VTypeName(tmp));

    case VNull:
    case VBool:
    case VInt:
    case VFloat:
    case VList:
    case VHashMap:
    case VOrderedMap:
        return NoError;

    case VStr:
    case VIStr:
    }

    Value in = MTake(&vm->argstack.a[0]);
    char scratch[256];
    T2(Reader, Freer) ret = ValueToReader(in, sizeof(scratch), scratch);
    defer { FREE(ret._2); };

    T2(Value, Error) out = FastUnJSON(vm->zone, ret._1);
    if (out._2.tab) {
        VMArgsRestore(vm);
        VRelease(out._1);
        return out._2;
    }

    MSet(&vm->argstack.a[0], out._1);
    return NoError;
}

IMPLEMENT_CUSTOM(Cmd, FromSingleJSONCmd, Empty)
    .RunStack = fromSingleJSONRunStack,
END_IMPLEMENT

Error toSingleJSONRunStack(void *, VM *vm, i32 inLen) {
    assert(inLen == 1);
    assert(vm->argstack.len == 1);

    Value in = MTake(&vm->argstack.a[0]);
    defer { VRelease(in); }

    Bytes b = ZBytes(vm->zone, 128 - ValueSize);
    Error err = ValueFormatAsJSON(in, F(), MkIface(BytesWriter, &b));
    MSet(&vm->argstack.a[0], MkStrFromBytes(b));
    if (err.tab) {
        VMArgsRestore(vm);
        return err;
    }
    return NoError;
}

IMPLEMENT_CUSTOM(Cmd, ToSingleJSONCmd, Empty)
    .RunStack = toSingleJSONRunStack,
END_IMPLEMENT

static Error fromJSON(void *, VM *vm) {
    defer { VMArgsRestore(vm); }

    for (;;) {
        Value v = ICALL(vm->in, Next);
        Error err = AS(v, Error);
        if (err.tab) {
            return ErrSkip(err, ErrEOF);
        }

        Reader r = AS(v, Reader);
        Freer f = {};
        defer { FREE(f); }

        char scratch[256];
        if (!r.tab) {
            auto ret = ValueToReader(v, sizeof(scratch), scratch);
            r = ret._1;
            f = ret._2;
        }

        for (;;) {
            T2(Value, Error) ret = FastUnJSON(vm->zone, r);
            err = ret._2;
            if (err.tab) {
                return ErrSkip(err, ErrEOF);
            }
            TRY(SinkPut(&vm->out, ret._1));
        }

        if (!err.tab) {
            return err;
        }
    }

    return NoError;
}

IMPLEMENT_CUSTOM(Cmd, FromJSONCmd, Empty)
    .Run = fromJSON
END_IMPLEMENT

static Error toJSON(void *, VM *vm) {
    defer { VMArgsRestore(vm); }

    Writer w = MkIface(SinkWriter, &vm->out);
    defer { WriterFlush(w); }

    for (;;) {
        Value v = NextLine(vm->zone, vm->in);
        Error err = AS(v, Error);
        if (err.tab) {
            return ErrSkip(err, ErrEOF);
        }

        defer { VRelease(v); }
        TRY(VTypeTab(v)->ToJSON(v, w));
        TRY(FPutLit("\n", w));
    }
    return NoError;
}

IMPLEMENT_CUSTOM(Cmd, ToJSONCmd, Empty)
    .Run = toJSON
END_IMPLEMENT
