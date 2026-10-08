// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "vm/vm.h"

#include "vm/command.h"

#include "testing/testing.h"

void TestArgs() {
    ExValues orig = LOCAL(ExValues, 16);
    VM *vm = &(VM){
        .argstack = orig,
    };

    VMArgsSave(vm, 10);
    VMArgsRestore(vm);

    ExpectPtrEqual(vm->argstack.a, orig.a);
    ExpectISizeEqual(vm->argstack.len, 0);
    ExpectISizeEqual(vm->argstack.cap, orig.cap);
}

void TestArgs2() {
    ExValues orig = LOCAL(ExValues, 16);
    VM *vm = &(VM){
        .argstack = orig,
    };

    VMArgsSave(vm, 5);
    VMArgsSave(vm, 4);
    VMArgsRestore(vm);
    VMArgsSave(vm, 3);
    VMArgsRestore(vm);
    VMArgsRestore(vm);

    ExpectPtrEqual(vm->argstack.a, orig.a);
    ExpectISizeEqual(vm->argstack.len, 0);
    ExpectISizeEqual(vm->argstack.cap, orig.cap);
}

void TestStack() {
    MemValues orig = LOCAL(MemValues, 16);
    VM *vm = &(VM){
        .stack = orig,
    };

    VMEnter(vm, 5);
    VMEnter(vm, 3);
    VMEnter(vm, 2);
    VMLeave(vm);
    VMLeave(vm);
    VMEnter(vm, 4);
    VMLeave(vm);
    VMLeave(vm);

    ExpectPtrEqual(vm->stack.a, orig.a);
    ExpectISizeEqual(vm->stack.len, 0);
    ExpectISizeEqual(vm->stack.cap, orig.cap);
}

void TestDefers() {
    MemValues orig = LOCAL(MemValues, 32);
    ExValues args = LOCAL(ExValues, 1);
    VM *vm = &(VM){
        .stack = orig,
        .argstack = args,
    };

    CmdTest cb = {};
    Cmd cmd = MkIface(CmdTestCmd, &cb);

    VMEnter(vm, 5); {
        VMDefer(vm, PackIface(cmd));
        VMDefer(vm, PackIface(cmd));

        VMEnter(vm, 5); {
            VMDefer(vm, PackIface(cmd));
            ExpectISizeEqual(cb.calls, 0);
        }
        VMLeave(vm);

        ExpectISizeEqual(cb.calls, 1);
    }
    VMLeave(vm);

    ExpectISizeEqual(cb.calls, 3);

    ExpectPtrEqual(vm->stack.a, orig.a);
    ExpectISizeEqual(vm->stack.len, 0);
    ExpectISizeEqual(vm->stack.cap, orig.cap);
}
