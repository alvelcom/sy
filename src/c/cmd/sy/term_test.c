// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "term.h"

#include "testing/testing.h"


void TestTermWidth() {
    struct {
        i32 len;
        Str s;
    } tests[] = {
        { 0, S("") },
        { 1, S("w") },
        { 3, S("abc") },
        { 7, S("русский") },
        { 4, S("漢字") },

        { 4, S("\e[0;30mtest") },
        { 4, S("\e[0;30mtest\e[0m") },
        { 4, S("\e[1;30mtest\e[0m") },
    };

    for (i32 i = 0; i < sizeof(tests)/sizeof(*tests); i++) {
        Str s = tests[i].s;
        if (ExpectISizeEqual(TermWidth(s, NULL, NULL), tests[i].len)) {
            Printf("for '%s'\n", s);
        }
    }
}
