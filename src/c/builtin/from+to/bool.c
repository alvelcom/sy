// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "vm/command.h"

static Error fromRunStack(void *, VM *vm, i32 inLen) {
    Value v = MTake(&IDX(vm->argstack, 0));

    if (VIsStr(v)) {
        if (VStrEqual(v, MkIStrLit("true"))) {
            VRelease(v);
            v = MkBool(true);
        } else if (VStrEqual(v, MkIStrLit("false"))) {
            VRelease(v);
            v = MkBool(false);
        } else {
            Arena a = {};
            defer { FreeArena(&a); }
            Str s = VStrToStr(&a, v);
            VRelease(v);
            VMArgsRestore(vm);
            return Errorf(
                "bool", "expected either \"true\" or \"false\", but got %s",
                StrInplaceCut(s, 40)
            );
        }
    }

    if (VType(v) != VBool) {
        VRelease(v);
        VMArgsRestore(vm);
        return Errorf("bool", "expected bool, but got %s", VTypeName(v));
    }

    MSet(&IDX(vm->argstack, 0), v);
    return NoError;
}

static Error toRunStack(void *, VM *vm, i32 inLen) {
    Value v = MTake(&IDX(vm->argstack, 0));

    if (VIsStr(v)) {
        if (VStrEqual(v, MkIStrLit("true"))) {
            VRelease(v);
            v = MkBool(true);
        } else if (VStrEqual(v, MkIStrLit("false"))) {
            VRelease(v);
            v = MkBool(false);
        } else {
            Arena a = {};
            defer { FreeArena(&a); }
            Str s = VStrToStr(&a, v);
            VRelease(v);
            VMArgsRestore(vm);
            return Errorf(
                "bool", "expected either \"true\" or \"false\", but got %q",
                StrInplaceCut(s, 40)
            );
        }
    }

    if (VType(v) != VBool) {
        VRelease(v);
        return Errorf("bool", "expected bool, but got %s", VTypeName(v));
    }

    vm->argstack.a[0].v = v._bool.b ? MkIStrLit("true") : MkIStrLit("false");
    return NoError;
}

IMPLEMENT_CUSTOM(Cmd, FromSingleBoolCmd, Empty)
    .RunStack = fromRunStack,
END_IMPLEMENT

IMPLEMENT_CUSTOM(Cmd, ToSingleBoolCmd, Empty)
    .RunStack = toRunStack,
END_IMPLEMENT

IMPLEMENT_CUSTOM(FmtCmd, BoolFmtCmd, Empty)
    .From = fromRunStack,
    .To = toRunStack,
END_IMPLEMENT
