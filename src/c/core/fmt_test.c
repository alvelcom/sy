// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/fmt.h"

#include "core/strbuf.h"
#include "testing/testing.h"

void TestFPrintf_Int() {
    Bytes buf = LOCAL(Bytes, 64);
    i32 a = 1;
    i32 b = -1;
    FPrintf(
        MkIface(BytesWriter, &buf),
        "Fmt: %d, %d",
        a, b
    );

    Str res = BytesToStr(buf);
    ExpectStrEqual(res, S("Fmt: 1, -1"));
}

void TestFPrintf_Str() {
    Bytes buf = LOCAL(Bytes, 64);
    FPrintf(
        MkIface(BytesWriter, &buf),
        "Fmt: %s, %s",
        S("A"), S("B")
    );

    Str res = BytesToStr(buf);
    ExpectStrEqual(res, S("Fmt: A, B"));
}

void TestFPrintf_QuotedStr() {
    Bytes buf = LOCAL(Bytes, 64);
    FPrintf(
        MkIface(BytesWriter, &buf),
        "Fmt: %q, %+q",
        S("a\"\n"), S("b \"\r")
    );

    Str res = BytesToStr(buf);
    ExpectStrEqual(res, S("Fmt: \"a\\\"\\n\", \"b \\\"\\r\""));
}


