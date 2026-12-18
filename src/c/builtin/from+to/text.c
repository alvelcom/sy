// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/buffered_io.h"
#include "core/bytes.h"

#include "vm/command.h"
#include "vm/linebuilder.h"

static Error toText(void *, VM *vm) {
    defer { VMArgsRestore(vm); }
    Bytes out = ZBytes(vm->zone, 128 - ValueSize);

    for (;;) {
        Error err = NextLineAppend(vm->zone, &vm->in, &out);
        if (err.tab && ErrEq(err, ErrEOF)) {
            break;
        } else if (err.tab) {
            free(out.a);
            return err;
        }
        BytesWrite(&out, B("\n"));
    }

    return SinkPut(&vm->out, MkStrFromBytes(out));
}

static Error fromText(void *, VM *vm) {
    defer { VMArgsRestore(vm); }
    
    for (;;) {
        Value v = SourceNext(vm->zone, &vm->in);
        Error err = AS(v, Error);
        if (err.tab && ErrEq(err, ErrEOF)) {
            break;
        } else if (err.tab) {
            return err;
        }

        if (!VIsStr(v)) {
            TRY(SinkPut(&vm->out, v));
            continue;
        }
        defer { VRelease(v); }

        Writer w = MkIface(SinkWriter, &vm->out);
        defer { WriterFlush(w); }
        TRY(VStrRawWrite(v, w));
    }

    return NoError;
}


IMPLEMENT_CUSTOM(Cmd, ToTextCmd, Empty)
    .Run = toText
END_IMPLEMENT
IMPLEMENT_CUSTOM(Cmd, FromTextCmd, Empty)
    .Run = fromText
END_IMPLEMENT
