// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "runner.h"

#include "core/buffered_io.h"
#include "core/fmt.h"

#define Log(msg) \
        Printf("%zs:%d: %zs\n", __FILE__, __LINE__, msg)

#define Logf(fmt, ...) \
        Printf("%zs:%d: " fmt "\n", __FILE__, __LINE__, ##__VA_ARGS__)

#define Fail(msg) do {          \
        current->failed = true; \
        Log(msg);               \
    } while (0)

#define Failf(fmt, ...) do {    \
        current->failed = true; \
        Logf(fmt, __VA_ARGS__); \
    } while (0)

#define ExpectNoError(got) expectNoError((got), S(#got), S(__FILE__), __LINE__)
#define ExpectError(got) expectError((got), S(#got), S(__FILE__), __LINE__)

#define ExpectStrEqual(got, exp)     _expect(expectStrEqual,     got, exp)
#define ExpectStrHasPrefix(got, exp) _expect(expectStrHasPrefix, got, exp)
#define ExpectISizeEqual(got, exp)   _expect(expectISizeEqual,   got, exp)
#define ExpectBoolEqual(got, exp)    _expect(expectBoolEqual,    got, exp)
#define ExpectRuneEqual(got, exp)    _expect(expectRuneEqual,    got, exp)

#define ExpectPtrEqual(got, exp) _expect(expectPtrEqual, (void*)got, (void*)exp)

#define _expect(func, got, exp)     \
    func(                           \
        got,          exp,          \
        S(#got), S(#exp), \
        S(__FILE__), __LINE__  \
    )

static inline bool expectNoError(
    Error err, Str errExpr, Str file, i32 line
) {
    if (!err.tab) {
        assert(!err.self);
        return false;
    }

    DECL_BUF_WRITER(buf, StdOut, 1024)

    current->failed = true;
    FPrintf(buf, "%s:%d: No error expected but got:\n\t", file, line);
    ICALL(err, Error, buf);
    FPrintf(buf, "\n\n");
    return true;
}

static inline bool expectError(
    Error err, Str errExpr, Str file, i32 line
) {
    if (err.tab) {
        FREE(err);
        return false;
    }

    current->failed = true;
    Printf("%s:%d: Error expected but got nothing\n\n", file, line);
    return true;
}

static inline bool expectStrEqual(
    Str got,     Str exp,
    Str gotExpr, Str expExpr,
    Str file,    i32 line
) {
    if (StrEqual(got, exp)) {
        return false;
    }

    Printf("%s:%d: Strings should be equal:\n", file, line);
    Printf("       got: %+q \t(len %zd)\n", got, got.len);
    Printf("  expected: %+q \t(len %zd)\n\n", exp, exp.len);
    current->failed = true;
    return true;
}

static inline bool expectStrHasPrefix(
    Str got,     Str exp,
    Str gotExpr, Str expExpr,
    Str file,    i32 line
) {
    if (StrHasPrefix(got, exp)) {
        return false;
    }

    Printf("%s:%d: Strings should have a prefix:\n", file, line);
    Printf("     got: %+q \t(len %zd)\n", got, got.len);
    Printf("  prefix: %+q \t(len %zd)\n\n", exp, exp.len);
    current->failed = true;
    return true;
}

static inline bool expectISizeEqual(
    isize got,   isize exp,
    Str gotExpr, Str expExpr,
    Str file,    i32 line
) {
    if (got == exp) {
        return false;
    }

    Printf("%s:%d: isize ints should be equal:\n", file, line);
    Printf("       got: %4zd (0x%04x) via %s\n", got, got, gotExpr);
    Printf("  expected: %4zd (0x%04x) via %s\n", exp, exp,expExpr);
    Printf("Difference is %zd (0x%04zx)\n\n", got - exp, got - exp);
    current->failed = true;
    return true;
}

static inline bool expectRuneEqual(
    rune got,    rune exp,
    Str gotExpr, Str expExpr,
    Str file,    i32 line
) {
    if (got == exp) {
        return false;
    }

    Printf("%s:%d: runes should be equal:\n", file, line);
    Printf("       got: '%c' (%U) via %s\n", got, got, gotExpr);
    Printf("  expected: '%c' (%U) via %s\n", exp, exp,expExpr);
    Printf("Difference is %zd (0x%04zx)\n\n", got - exp, got - exp);
    current->failed = true;
    return true;
}

static inline bool expectBoolEqual(
    bool got,    bool exp,
    Str gotExpr, Str expExpr,
    Str file,    i32 line
) {
    if (got == exp) {
        return false;
    }

    Printf("%s:%d: bools should be equal:\n", file, line);
    Printf("       got: %zs via %s\n", got ? "true " : "false", gotExpr);
    Printf("  expected: %zs via %s\n\n", exp ? "true " : "false", expExpr);
    current->failed = true;
    return true;
}


static inline bool expectPtrEqual(
    void *got,   void *exp,
    Str gotExpr, Str expExpr,
    Str file,    i32 line
) {
    if (got == exp) {
        return false;
    }

    Printf("%s:%d: pointers should be equal:\n", file, line);
    Printf("       got: %8p via %s\n", got, gotExpr);
    Printf("  expected: %8p via %s\n\n", exp, expExpr);

    isize diff = (intptr_t)got - (intptr_t)exp;
    Printf("Difference is %zd (0x%04zx)\n", diff, diff);
    current->failed = true;
    return true;
}
