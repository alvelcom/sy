// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/bytes.h"

#include "vm/command.h"
#include "vm/linebuilder.h"

static Str getHeader(Str s) {
    if (s.len > S("-- --").len
        && StrHasPrefix(s, S("-- "))
        && StrHasSuffix(s, S(" --"))
    ) {
        return SUBSLICE(s, S("-- ").len, s.len - S(" --").len);
    }
    return (Str){};
}

static Error fromTxTarRun(void *, VM *vm) {
    defer { VMArgsRestore(vm); }

    Bytes name = {};
    Bytes buf = {};
    defer { free(name.a); free(buf.a); }

    for (;;) {
        Value v = SourceNext(vm->zone, &vm->in);
        Error err = AS(v, Error);
        if (err.tab && ErrEq(err, ErrEOF)) {
            TRY(SinkPut(&vm->out, MkStr(vm->zone, BytesToStr(buf))));
            TRY(SinkPut(&vm->out, MkEmptyMap));
            return NoError;
        } else if (err.tab) {
            return err;
        }
        defer { VRelease(v); }

        if (!VIsStr(v)) {
            return Errorf(
                "txtar", "input should be a string, but got %q", VTypeName(v)
            );
        }
        Str s = VStrRef(&v);
        Str hdr = getHeader(s);
        if (hdr.len) {
            TRY(SinkPut(&vm->out, MkStr(vm->zone, BytesToStr(buf))));
            buf.len = 0;

            BytesWrite(&name, StrToBytes(hdr));
            break;
        } else {
            if (buf.len) {
                BytesWrite(&buf, B("\n"));
            }
            BytesWrite(&buf, StrToBytes(s));
        }
    }

    MemValue map = { MkEmptyMap };
    for (;;) {
        Value v = SourceNext(vm->zone, &vm->in);
        Error err = AS(v, Error);
        if (err.tab) {
            MMapSet(
                vm->zone, &map,
                MkStr(vm->zone, BytesToStr(name)),
                MkStr(vm->zone, BytesToStr(buf))
            );
            TRY(SinkPut(&vm->out, map.v));
            return ErrSkip(err, ErrEOF);
        }
        defer { VRelease(v); }

        Str s = VStrRef(&v);
        Str hdr = getHeader(s);
        if (hdr.len == 0) {
            if (buf.len) {
                BytesWrite(&buf, B("\n"));
            }
            BytesWrite(&buf, StrToBytes(s));
        } else {
            MMapSet(
                vm->zone, &map,
                MkStr(vm->zone, BytesToStr(name)),
                MkStr(vm->zone, BytesToStr(buf))
            );
            name.len = 0;
            buf.len = 0;
            BytesWrite(&name, StrToBytes(hdr));
        }
    }
    
}

IMPLEMENT_CUSTOM(Cmd, FromTxTarCmd, Empty)
    .Run = fromTxTarRun,
END_IMPLEMENT

static Error writeFile(void *self, Value CONSUME key, Value CONSUME value) {
    Writer w = *(Writer *)self;
    defer { VRelease(key); VRelease(value); }

    return UNTIL_ERROR(
        FPutLit("-- ", w),
        VTermWrite(key, w),
        FPutLit(" --\n", w),
        VStrRawWrite(value, w),
        ICALL(w, Write, B("\n"))
    );
}

static Error toTxTarRun(void *, VM *vm) {
    defer { VMArgsRestore(vm); }

    Writer w = MkIface(SinkWriter, &vm->out);
    defer { WriterFlush(w); }

    Value v = SourceNext(vm->zone, &vm->in);
    Error err = AS(v, Error);
    if (err.tab) {
        return ErrSkip(err, ErrEOF);
    }

    if (VIsStr(v)) {
        Value tmp = v;
        defer { VRelease(tmp); }
        TRY(VStrRawWrite(v, w));
        TRY(ICALL(w, Write, B("\n")));

        v = SourceNext(vm->zone, &vm->in);
        Error err = AS(v, Error);
        if (err.tab) {
            return ErrSkip(err, ErrEOF);
        }
    }

    defer { VRelease(v); }
    for (;;) {
        if (!VIsMap(v)) {
            return Errorf("txtar", "bad type %q, expected some map", VTypeName(v));
        }
        TRY(VIterate2(v, MkFunc(KeyValueIterator, writeFile, &w)));

        v = SourceNext(vm->zone, &vm->in);
        Error err = AS(v, Error);
        if (err.tab) {
            return ErrSkip(err, ErrEOF);
        }
    }
    return NoError;
}

IMPLEMENT_CUSTOM(Cmd, ToTxTarCmd, Empty)
    .Run = toTxTarRun
END_IMPLEMENT
