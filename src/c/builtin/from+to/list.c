// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/buffered_io.h"

#include "vm/command.h"
#include "vm/linebuilder.h"

static Error toList(void *, VM *vm) {
    defer { VMArgsRestore(vm); }

    Value v = SourceNextAll(vm->zone, &vm->in);
    Error err = AS(v, Error);
    if (err.tab) {
        return err;
    }
    return SinkPut(&vm->out, v);
}

static Error fromList(void *, VM *vm) {
    defer { VMArgsRestore(vm); }
    
    for (;;) {
        Value v = SourceNext(vm->zone, &vm->in);
        Error err = AS(v, Error);
        if (err.tab && ErrEq(err, ErrEOF)) {
            break;
        } else if (err.tab) {
            return err;
        }

        if (VSupportsBatching(v)) {
            TRY(SinkPutBatch(&vm->out, v));
        } else {
            TRY(SinkPut(&vm->out, v));
        }
    }

    return NoError;
}


IMPLEMENT_CUSTOM(Cmd, ToListCmd, Empty)
    .Run = toList
END_IMPLEMENT
IMPLEMENT_CUSTOM(Cmd, FromListCmd, Empty)
    .Run = fromList
END_IMPLEMENT
