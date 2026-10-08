// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "vm/command.h"

#include "testing/testing_value.h"

static OptMapper testHead = {
    .frame.stackSize = 2,
    .groups = SLICE(ArgGroups, {
        .head = SLICE(ArgDsts, {MkLocalVarLoc(0)}),
        .elipsis  = {MkLocalVarLoc(1)}
    })
};

static OptMapper testOptional = {
    .frame.stackSize = 2,
    .groups = SLICE(ArgGroups, {
        .optional = SLICE(ArgDsts, {MkLocalVarLoc(0)}),
        .elipsis  = {MkLocalVarLoc(1)}
    })
};

static OptMapper testAll = {
    .frame.stackSize = 2,
    .groups = SLICE(ArgGroups, {
        .head = SLICE(ArgDsts, {MkLocalVarLoc(0)}),
        .optional = SLICE(ArgDsts, {MkLocalVarLoc(1)}),
        .elipsis = {MkLocalVarLoc(2)},
    })
};

static OptMapper testLong = {
    .frame.stackSize = 1,
    .longOpts = SLICE(OptKVs, {
        .name = S("trace"),
        .dst  = {MkLocalVarLoc(0)}
    })
};

static OptMapper testBool = {
    .frame.stackSize = 1,
    .longOpts = SLICE(OptKVs, {
        .name = S("trace"),
        .dst  = {MkLocalVarLoc(0)},
        .isBool = true
    })
};

void TestOptMapper_Head() {
    VM vm = {
        .stack = LOCAL(MemValues, 10),
        .argstack = SLICE(ExValues, {MkIStrLit("c")}, {MkIStrLit("b")}, {MkIStrLit("a")})
    };
    vm.stack.len = 2;
    defer { MCleanAll(vm.stack); }

    Error err = OptMapperProcess(&testHead, &vm, vm.argstack);
    ExpectNoError(err);
    FREE(err);

    ExpectValueStrEqual(IDX(vm.stack, 0).v, S("a"));

    Value list = VBorrow(IDX(vm.stack, 1).v);
    ExpectValueStrEqual(VIndexInt(list, 0), S("b"));
    ExpectValueStrEqual(VIndexInt(list, 1), S("c"));

    if (current->failed) {
        Printf("stack = %v\n", MkIface(MemValuesTI, &vm.stack));
        Printf("argstack = %v\n", MkIface(ExValuesTI, &vm.argstack));
    }
}

void TestOptMapper_Optional() {
    VM vm = {
        .stack = LOCAL(MemValues, 10),
        .argstack = SLICE(ExValues, {MkIStrLit("c")}, {MkIStrLit("b")}, {MkIStrLit("a")})
    };
    vm.stack.len = 2;
    defer { MCleanAll(vm.stack); }

    Error err = OptMapperProcess(&testOptional, &vm, vm.argstack);
    ExpectNoError(err);
    FREE(err);

    ExpectValueStrEqual(IDX(vm.stack, 0).v, S("a"));

    Value list = VBorrow(IDX(vm.stack, 1).v);
    ExpectValueStrEqual(VIndexInt(list, 0), S("b"));
    ExpectValueStrEqual(VIndexInt(list, 1), S("c"));

    if (current->failed) {
        Printf("stack = %v\n", MkIface(MemValuesTI, &vm.stack));
        Printf("argstack = %v\n", MkIface(ExValuesTI, &vm.argstack));
    }
}

void TestOptMapper_All5() {
    VM vm = {
        .stack = LOCAL(MemValues, 10),
        .argstack = SLICE(
            ExValues,
            {MkIStrLit("e")},
            {MkIStrLit("d")},
            {MkIStrLit("c")},
            {MkIStrLit("b")},
            {MkIStrLit("a")}
        )
    };
    vm.stack.len = 3;
    defer { MCleanAll(vm.stack); }

    Error err = OptMapperProcess(&testAll, &vm, vm.argstack);
    ExpectNoError(err);
    FREE(err);

    ExpectValueStrEqual(IDX(vm.stack, 0).v, S("a"));
    ExpectValueStrEqual(IDX(vm.stack, 1).v, S("b"));

    Value list = VBorrow(IDX(vm.stack, 2).v);
    ExpectValueStrEqual(VIndexInt(list, 0), S("c"));
    ExpectValueStrEqual(VIndexInt(list, 1), S("d"));
    ExpectValueStrEqual(VIndexInt(list, 2), S("e"));

    if (current->failed) {
        Printf("stack = %v\n", MkIface(MemValuesTI, &vm.stack));
        Printf("argstack = %v\n", MkIface(ExValuesTI, &vm.argstack));
    }
}

void TestOptMapper_All4() {
    VM vm = {
        .stack = LOCAL(MemValues, 10),
        .argstack = SLICE(
            ExValues,
            {MkIStrLit("d")},
            {MkIStrLit("c")},
            {MkIStrLit("b")},
            {MkIStrLit("a")}
        )
    };
    vm.stack.len = 3;
    defer { MCleanAll(vm.stack); }

    Error err = OptMapperProcess(&testAll, &vm, vm.argstack);
    ExpectNoError(err);
    FREE(err);

    ExpectValueStrEqual(IDX(vm.stack, 0).v, S("a"));
    ExpectValueStrEqual(IDX(vm.stack, 1).v, S("b"));

    Value list = VBorrow(IDX(vm.stack, 2).v);
    ExpectValueStrEqual(VIndexInt(list, 0), S("c"));
    ExpectValueStrEqual(VIndexInt(list, 1), S("d"));

    if (current->failed) {
        Printf("stack = %v\n", MkIface(MemValuesTI, &vm.stack));
        Printf("argstack = %v\n", MkIface(ExValuesTI, &vm.argstack));
    }
}

void TestOptMapper_All3() {
    VM vm = {
        .stack = LOCAL(MemValues, 10),
        .argstack = SLICE(
            ExValues,
            {MkIStrLit("c")},
            {MkIStrLit("b")},
            {MkIStrLit("a")}
        )
    };
    vm.stack.len = 3;
    defer { MCleanAll(vm.stack); }

    Error err = OptMapperProcess(&testAll, &vm, vm.argstack);
    ExpectNoError(err);
    FREE(err);

    ExpectValueStrEqual(IDX(vm.stack, 0).v, S("a"));
    ExpectValueStrEqual(IDX(vm.stack, 1).v, S("b"));

    Value list = VBorrow(IDX(vm.stack, 2).v);
    ExpectISizeEqual(VLen(list), 1);

    if (current->failed) {
        Printf("stack   = %v\n", MkIface(MemValuesTI, &vm.stack));
        Printf("argstack = %v\n", MkIface(ExValuesTI, &vm.argstack));
    }
}

void TestOptMapper_All2() {
    VM vm = {
        .stack = LOCAL(MemValues, 10),
        .argstack = SLICE(
            ExValues,
            {MkIStrLit("b")},
            {MkIStrLit("a")}
        )
    };
    vm.stack.len = 3;
    defer { MCleanAll(vm.stack); }

    Error err = OptMapperProcess(&testAll, &vm, vm.argstack);
    ExpectNoError(err);
    FREE(err);

    ExpectValueStrEqual(IDX(vm.stack, 0).v, S("a"));
    ExpectValueStrEqual(IDX(vm.stack, 1).v, S("b"));

    Value list = VBorrow(IDX(vm.stack, 2).v);
    ExpectISizeEqual(VLen(list), 0);

    if (current->failed) {
        Printf("stack   = %v\n", MkIface(MemValuesTI, &vm.stack));
        Printf("argstack = %v\n", MkIface(ExValuesTI, &vm.argstack));
    }
}

void TestOptMapper_All1() {
    VM vm = {
        .stack = LOCAL(MemValues, 10),
        .argstack = SLICE(
            ExValues,
            {MkIStrLit("a")}
        )
    };
    vm.stack.len = 3;
    defer { MCleanAll(vm.stack); }

    Error err = OptMapperProcess(&testAll, &vm, vm.argstack);
    ExpectNoError(err);
    FREE(err);

    ExpectValueStrEqual(IDX(vm.stack, 0).v, S("a"));
    ExpectValueEqual(IDX(vm.stack, 1).v, MkNull);

    Value list = VBorrow(IDX(vm.stack, 2).v);
    ExpectISizeEqual(VLen(list), 0);

    if (current->failed) {
        Printf("stack   = %v\n", MkIface(MemValuesTI, &vm.stack));
        Printf("argstack = %v\n", MkIface(ExValuesTI, &vm.argstack));
    }
}

void TestOptMapper_Long() {
    VM vm = {
        .stack = LOCAL(MemValues, 10),
        .argstack = SLICE(
            ExValues,
            {MkIStrLit("on")},
            {MkIStrLit("--trace")}
        )
    };
    vm.stack.len = 1;
    defer { MCleanAll(vm.stack); }

    Error err = OptMapperProcess(&testLong, &vm, vm.argstack);
    ExpectNoError(err);
    FREE(err);

    ExpectValueStrEqual(IDX(vm.stack, 0).v, S("on"));

    if (current->failed) {
        Printf("stack   = %v\n", MkIface(MemValuesTI, &vm.stack));
        Printf("argstack = %v\n", MkIface(ExValuesTI, &vm.argstack));
    }
}

void TestOptMapper_LongBool() {
    VM vm = {
        .stack = LOCAL(MemValues, 10),
        .argstack = SLICE(
            ExValues,
            {MkIStrLit("--trace")}
        )
    };
    vm.stack.len = 1;
    defer { MCleanAll(vm.stack); }

    Error err = OptMapperProcess(&testBool, &vm, vm.argstack);
    ExpectNoError(err);
    FREE(err);

    ExpectValueEqual(IDX(vm.stack, 0).v, MkBool(true));

    if (current->failed) {
        Printf("stack   = %v\n", MkIface(MemValuesTI, &vm.stack));
        Printf("argstack = %v\n", MkIface(ExValuesTI, &vm.argstack));
    }
}
