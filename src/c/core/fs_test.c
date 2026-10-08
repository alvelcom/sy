// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/fs.h"
#include "testing/testing.h"

void TestPathJoin() {
    Arena a = {};
    defer { FreeArena(&a); }

    struct {
        Str a, b;
        ZStr expected;
    } testCases[] = {
        { S("/"),          S("home"),        S("/home") },
        { S("/usr"),       S("bin"),         S("/usr/bin") },
        { S("/usr/local"), S("bin"),         S("/usr/local/bin") },
        { S("/"),          S("home/"),       S("/home") },
        { S("/usr"),       S("bin/"),        S("/usr/bin") },
        { S("/usr/local"), S("bin/"),        S("/usr/local/bin") },
        { S("/"),          S("../home"),     S("/home") },
        { S("/usr"),       S("../home"),     S("/home") },
        { S("/usr/local"), S("../bin"),      S("/usr/bin") },
        { S("/"),          S("../home"),     S("/home") },
        { S("/usr"),       S("../home"),     S("/home") },
        { S("/usr/local"), S("../bin"),      S("/usr/bin") },
        { S("/"),          S("../../home"),  S("/home") },
        { S("/usr"),       S("../../home"),  S("/home") },
        { S("/usr/local"), S("../../bin"),   S("/bin") },

        { S("/"),          S("home//user"),  S("/home/user") },
        { S("/usr"),       S("local//bin"),  S("/usr/local/bin") },
        { S("/usr/local"), S("share//man"),  S("/usr/local/share/man") },
        { S("/"),          S("home//user/"), S("/home/user") },
        { S("/usr"),       S("local//bin/"), S("/usr/local/bin") },
        { S("/usr/local"), S("share//man/"), S("/usr/local/share/man") },
        { S("/"),          S("home//user//"),S("/home/user") },
        { S("/usr"),       S("local//bin//"),S("/usr/local/bin") },
        { S("/usr/local"), S("share//man//"),S("/usr/local/share/man") },

        { S("/"),          S("/"),           S("/") },
        { S("/usr"),       S("/"),           S("/") },
        { S("/usr/local"), S("/"),           S("/") },
        { S("/"),          S("/.."),         S("/") },
        { S("/usr"),       S("/.."),         S("/") },
        { S("/usr/local"), S("/.."),         S("/") },
        { S("/"),          S("/../.."),      S("/") },
        { S("/usr"),       S("/../.."),      S("/") },
        { S("/usr/local"), S("/../.."),      S("/") },
        { S("/"),          S("/bin"),        S("/bin") },
        { S("/usr"),       S("/bin"),        S("/bin") },
        { S("/usr/local"), S("/bin"),        S("/bin") },
        { S("/"),          S("/bin/.."),     S("/") },
        { S("/usr"),       S("/bin/.."),     S("/") },
        { S("/usr/local"), S("/bin/.."),     S("/") },
        { S("/"),          S("/../bin"),     S("/bin") },
        { S("/usr"),       S("/../bin"),     S("/bin") },
        { S("/usr/local"), S("/../bin"),     S("/bin") },

        { S("/"),          S("/usr/bin"),    S("/usr/bin") },
        { S("/usr"),       S("/usr/bin"),    S("/usr/bin") },
        { S("/usr/local"), S("/usr/bin"),    S("/usr/bin") },
        { S("/"),          S("/usr/bin/.."), S("/usr") },
        { S("/usr"),       S("/usr/bin/.."), S("/usr") },
        { S("/usr/local"), S("/usr/bin/.."), S("/usr") },
        { S("/"),          S("/usr/../bin"), S("/bin") },
        { S("/usr"),       S("/usr/../bin"), S("/bin") },
        { S("/usr/local"), S("/usr/../bin"), S("/bin") },
        { S("/"),          S("/usr//bin"),   S("/usr/bin") },
        { S("/usr"),       S("/usr//bin"),   S("/usr/bin") },
        { S("/usr/local"), S("/usr//bin"),   S("/usr/bin") },

        { S("/"),          S(""),            S("/") },
        { S("/usr"),       S(""),            S("/usr") },
        { S("/usr/local"), S(""),            S("/usr/local") },
    };

    for (i32 i = 0; i < ARRAY_LEN(testCases); i++) {
        typeof(testCases[0]) tc = testCases[i];
        ZStr result = PathJoin(&a, tc.a, tc.b);
        if (ExpectStrEqual(result, tc.expected)) {
            Printf("\tfrom PathJoin(_, %q, %q)\n\n", tc.a, tc.b);
        }
        if (result.a[result.len] != '\0') {
            Failf("PathJoin(_, %q, %q) returned %q without NUL terminator\n", tc.a, tc.b, result);
        }
    }
}
