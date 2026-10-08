// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/defer.h"
#include "core/reflection.h"

#include "vm/command.h"

static Error dumpRun(void *, VM *vm) {
    ExValues args = vm->argstack;
    defer { VMArgsRestore(vm); }

    if (args.len == 2 && VType(args.a[0].v) == VExpand) {
    } else if (args.len != 1) {
        return Errorf("rc", "runtime dump: exactly one argument expected");
    }

    Writer w = MkIface(SinkWriter, &vm->err);
    defer { SinkFlush(&vm->err); }

    Value v = LAST(args).v;
    TRY(FPrintf(
        w, "%02x%02x%02x%02x%02x%02x%02x%02x  %02x%02x%02x%02x%02x%02x%02x%02x:"
        " tag=%x borrow=%d type=%s(0x%X)\n",
        v.data8[0x0], v.data8[0x1], v.data8[0x2], v.data8[0x3], 
        v.data8[0x4], v.data8[0x5], v.data8[0x6], v.data8[0x7], 
        v.data8[0x8], v.data8[0x9], v.data8[0xA], v.data8[0xB], 
        v.data8[0xC], v.data8[0xD], v.data8[0xE], v.data8[0xF], 
        v.tag, v.borrow, VTypeName(v), VType(v)
    ));

    Stored *s = VStored(v);
    if (s) {
        TRY(FPrintf(w, "*%p: size=%d rc=%d borrow=%b\n", s, s->size, s->refCounter, v.borrow));
    }

    return NoError;
}

TYPE_INFO_EMPTY_IFACE(RuntimeDumpCmd);
IMPLEMENT_CUSTOM(Cmd, RuntimeDumpCmd, Empty)
    .selfTI = &RuntimeDumpCmdEmptyTI,
    .Run = dumpRun,
END_IMPLEMENT
