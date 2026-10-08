// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "testing/testing.h"
#include "vm/value.h"

#define ExpectValueEqual(got, exp)    _expect(expectValueEqual,    got, exp)
#define ExpectValueStrEqual(got, exp) _expect(expectValueStrEqual, got, exp)

static inline bool expectValueEqual(
    Value got,   Value exp,
    Str gotExpr, Str expExpr,
    Str file,    i32 line
) {
    if (VEqual(got, exp)) {
        return false;
    }

    Printf("%s:%d: Values should be equal:\n", file, line);
    Printf("       got: %v\n", MkIface(ValueFormatter, &got));
    Printf("  expected: %v\n", MkIface(ValueFormatter, &exp));
    current->failed = true;
    return true;
}

static inline bool expectValueStrEqual(
    Value got,   Str exp,
    Str gotExpr, Str expExpr,
    Str file,    i32 line
) {
    if (!VIsStr(got)) {
        Printf("%s:%d: Value expected to be a string:\n", file, line);
        Printf("   got type %s\n", VTypeName(got));
        Printf("   %v\n", MkIface(ValueJSONFormatter, &got));
        current->failed = true;
        return true;
    }

    if (StrEqual(VStrRef(&got), exp)) {
        return false;
    }

    Printf("%s:%d: Value strings should be equal:\n", file, line);
    Printf("       got: %+q\n", VStrRef(&got));
    Printf("  expected: %+q\n", exp);
    current->failed = true;
    return true;
}

#define MustParse(s) MustParse_(S(s))

static inline Value MustParse_(Str s) {
    Reader r = MkIface(StrReader, &(struct StrReader){s});
    T2(Value, Error) ret = FastUnJSON(NULL, r);
    if (ret._2.tab) {
        Panicf("%w while parsing %+q", ret._2, s);
    }
    return ret._1;
}
