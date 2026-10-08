// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "vm/value.h"

#include <string.h>

#include "testing/testing.h"

static struct { char *raw, *formatted; } jsons[] = {
    // numbers
    {"1",         "1"},
    {" \t\n 1  ", "1"},
    {"-10",       "-10"},
    {"1.10",      "1.1"},
    {"0.0",       "0"},
    {"-10.1",     "-10.1"},

    // words
    {"null",    "null"},
    {"  null ", "null"},
    {"  true ", "true"},
    {" false ", "false"},

    // strings
    {"''", "''"},
    {"'abc'", "'abc'"},
    {"  'abc' ", "'abc'"},

    // arrays
    {"[]",              "[]"},
    {" [\t ] ",         "[]"},
    {" [ \n] ",         "[]"},
    {"[123,456]",       "[123, 456]"},
    {" [ 123 , 456 ] ", "[123, 456]"},
    {"  [  123    ,  456, 789 ]   ", "[123, 456, 789]"},

    // maps
    {"{}",                "{}"},
    {" { } ",             "{}"},
    {"{'123':46}",        "{'123': 46}"},
    {"{'abc': 'def'}",    "{'abc': 'def'}"},
    {"{ 'abc' : 'def' }", "{'abc': 'def'}"},

    {"{'z': 1, 'y': 2, 'x': 3}", "{'z': 1, 'y': 2, 'x': 3}"},

    {},
};

static void replaceChar(Str a, char old, char new) {
    for (isize i = 0; i < a.len; i++) {
        if (a.a[i] == old) {
            ((char *)a.a)[i] = new;
        }
    }
}

void testFastJSON(isize maxReadSize) {
    for (i32 i = 0; jsons[i].raw; i++) {
        Str raw = StrCCopy(current->arena, jsons[i].raw);
        Str exp = StrCCopy(current->arena, jsons[i].formatted);

        replaceChar(raw, '\'', '"');
        replaceChar(exp, '\'', '"');

        Printf("Test %d: %s\n", i, raw);

        Reader r = MkIface(StrReader, (&(struct StrReader){
            .s = raw,
            .maxReadSize = maxReadSize
        }));

        T2(Value, Error) ret = FastUnJSON(NULL, r);
        if (ret._2.tab) {
            VRelease(ret._1);
            Fail("No error expected");
        }

        Bytes buf = LOCAL(Bytes, 64);
        ValueFormatAsJSON(ret._1, F(), MkIface(FixedBytesWriter, &buf));
        if (ExpectStrEqual(BytesToStr(buf), exp)) {
            Formatter f = MkIface(ValueFormatter, &ret._1);
            Printf("  from test %d:\n\traw    = %+q\n\tparsed = %v\n", i, raw, f);
        }
        VRelease(ret._1);
    }
}

void TestFastJSON_full() { testFastJSON(0); }
void TestFastJSON_1()    { testFastJSON(1); }
void TestFastJSON_2()    { testFastJSON(2); }
void TestFastJSON_3()    { testFastJSON(3); }
void TestFastJSON_4()    { testFastJSON(4); }
