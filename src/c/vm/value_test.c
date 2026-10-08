// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "vm/value.h"

#include <stdio.h>

#include "core/defer.h"
#include "testing/testing_value.h"
#include "vm/alloc.h"

#define PRINTVAL(v, ...) ({                             \
    Printf("%zs = ", #v);                               \
    ValueFormat((v), F(__VA_ARGS__), StdOut); \
    Printf("\n");                                       \
})

#define PRINTVALJ(v, ...) ({                             \
    Printf("%zs = ", #v);                               \
    ValueFormatAsJSON((v), F(__VA_ARGS__), StdOut); \
    Printf("\n");                                       \
})

void TestSizes() {
    struct { const char *name; isize size; } types[] = {
        {"Value",      sizeof(Value)},
        {"ValueBool",  sizeof(ValueBool)},
        {"ValueInt",   sizeof(ValueInt)},
        {"ValueFloat", sizeof(ValueFloat)},
        {"ValueIStr",  sizeof(ValueIStr)},
        {"ValueStr",   sizeof(ValueStr)},
        {"ValueList",  sizeof(ValueList)},
        {"Stored",     sizeof(Stored)},
        {"ValueRef",   sizeof(ValueRef)},
        {"ValueTable", sizeof(ValueTable)},
        {},
    };

    for (i32 i = 0; types[i].name != NULL; i++) {
        Logf("sizeof(%-12zs) = %d", types[i].name, types[i].size);
        if (types[i].size > ValueSize) {
            Fail("↑ that's too big");
        }
    }
}

void TestValueType() {
    Value x = MkBool(true);
    ExpectISizeEqual(x.borrow, 0);
    ExpectISizeEqual(x.tag, VTPlain);
}

void TestTermWrite_NormalTypes() {
    struct { Value v; Str expect; } cases[] = {
        { MkNull,        S("null") },
        { MkBool(true),  S("true") },
        { MkBool(false), S("false") },
        { MkInt(52),     S("52") },
        { MkInt(0),      S("0") },
        { MkInt(-10),    S("-10") },
        { MkFloat(36.6), S("36.6") },
        { MkFloat(0),    S("0") },
        { MkFloat(-10),  S("-10") },
    };

    for (i32 i = 0; i < ARRAY_LEN(cases); i++) {
        Str expect = cases[i].expect;
        Logf("Test %d: %s", i, expect);

        Bytes buf = LOCAL(Bytes, 128);
        VTermWrite(cases[i].v, MkIface(FixedBytesWriter, &buf));

        ExpectStrEqual(BytesToStr(buf), expect);
    }
}

void TestTermWrite_Str() {
    struct { Str v;  Str expect; } cases[] = {
        { S("small"),  S("small") },
        { S("small\n"), S("\"small\\n\"") },
        { S("loooooooooooooooong"), S("loooooooooooooooong") },
        { S("loooooooooooooooong\n"), S("\"loooooooooooooooong\\n\"") },
    };

    for (i32 i = 0; i < ARRAY_LEN(cases); i++) {
        Str expect = cases[i].expect;
        Logf("Test %d: %s", i, expect);

        Value str = MkStr(NULL, cases[i].v);
        defer { VRelease(str); }

        Bytes buf = LOCAL(Bytes, 128);
        VTermWrite(str, MkIface(FixedBytesWriter, &buf));

        ExpectStrEqual(BytesToStr(buf), expect);
    }
}

void TestMap() {
    MemValue m = { MkEmptyMap };
    defer { VRelease(m.v); }

    Value noKey = MkNull;

    Log("Set test = 'val1'");
    MMapSet(NULL, &m, MkIStrLit("test"), MkIStrLit("val1"));
    ExpectValueEqual(MMapGet(&m, MkIStrLit("test")),  MkIStrLit("val1"));
    ExpectValueEqual(MMapGet(&m, MkIStrLit("test2")), noKey);
    ExpectValueEqual(MMapGet(&m, MkIStrLit("nope")),  noKey);

    Log("Set test2 = 'val2'");
    MMapSet(NULL, &m, MkIStrLit("test2"), MkIStrLit("val2"));
    ExpectValueEqual(MMapGet(&m, MkIStrLit("test")),  MkIStrLit("val1"));
    ExpectValueEqual(MMapGet(&m, MkIStrLit("test2")), MkIStrLit("val2"));
    ExpectValueEqual(MMapGet(&m, MkIStrLit("nope")),  noKey);

    Log("ReSet test = 'val3'");
    MMapSet(NULL, &m, MkIStrLit("test"), MkIStrLit("val3"));
    ExpectValueEqual(MMapGet(&m, MkIStrLit("test")),  MkIStrLit("val3"));
    ExpectValueEqual(MMapGet(&m, MkIStrLit("test2")), MkIStrLit("val2"));
    ExpectValueEqual(MMapGet(&m, MkIStrLit("nope")),  noKey);

}

void TestInterface() {
    Value v = PackIface(StdOut);

    DirectWriter w = AS(v, DirectWriter);
    ExpectPtrEqual(w.tab, StdOut.tab);
    ExpectPtrEqual(w.self, StdOut.self);

    Reader r = AS(v, Reader);
    ExpectPtrEqual(r.tab, NULL);
    ExpectPtrEqual(r.self, NULL);
}


void TestSplitOption_IStr() {
    Value opt = MkIStrLit("--opt=value");
    Value2 vv = VCompoundSplitOption(NULL, opt);
    ExpectStrEqual(VStrRef(&vv._1), S("--opt"));
    ExpectStrEqual(VStrRef(&vv._2), S("value"));
}

void TestSplitOption_Str() {
    Value opt = MkStr(NULL, S("--a-very-long-long-opt=value-is-also-quite-long"));
    Value2 vv = VCompoundSplitOption(NULL, opt);
    ExpectStrEqual(VStrRef(&vv._1), S("--a-very-long-long-opt"));
    ExpectStrEqual(VStrRef(&vv._2), S("value-is-also-quite-long"));
    VRelease(vv._1);
    VRelease(vv._2);
}

void TestListIndex() {
    MemValue slice = { MkList(NULL, 2, 0) };
    defer { VRelease(slice.v); }

    Error err = {};
    MemValue *ptr = VIndexUpdate(NULL, &slice, MkInt(0), &err);
    ExpectNoError(err);
    MSet(ptr, MkInt(42));

    ptr = VIndexUpdate(NULL, &slice, MkInt(1), &err);
    ExpectNoError(err);
    MSet(ptr, MkInt(69));

    Value v = VIndexInt(VBorrow(slice.v), 1);
    ExpectISizeEqual(v._int.i, 69);

    v = VIndexInt(VBorrow(slice.v), 1);
    ExpectISizeEqual(v._int.i, 69);

    v = VIndexInt(VBorrow(slice.v), 0);
    ExpectISizeEqual(v._int.i, 42);

    v = VIndexInt(VBorrow(slice.v), -2);
    ExpectISizeEqual(v._int.i, 42);

    v = VIndexInt(VBorrow(slice.v), -3);
    err = AS(v, Error);
    ExpectError(err);
}

void TestExpand_1to1() {
    ExValues src = SLICE(
        ExValues,
        {MkIStrLit("1")}, {MkIStrLit("2")}, {MkIStrLit("3")}
    );
    ExValues dst = SLICE(ExValues, {}, {}, {});

    Error err = ExValuesAssign(NULL, dst, src);
    ExpectNoError(err);
    ExpectValueStrEqual(IDX(dst, 0).v, S("1"));
    ExpectValueStrEqual(IDX(dst, 1).v, S("2"));
    ExpectValueStrEqual(IDX(dst, 2).v, S("3"));
}

void TestExpand_empty() {
    ExValues src = {};
    ExValues dst = {};

    Error err = ExValuesAssign(NULL, dst, src);
    ExpectNoError(err);
}

void TestExpand_3toE() {
    ExValues src = SLICE(
        ExValues,
        {MkIStrLit("1")}, {MkIStrLit("2")}, {MkIStrLit("3")}
    );
    ExValues dst = SLICE(ExValues, {{ .type = VExpand }}, {});

    Error err = ExValuesAssign(NULL, dst, src);
    ExpectNoError(err);
    Value result = MTake(&dst.a[1]);
    ExpectISizeEqual(VLen(result), 3);

    ExpectValueStrEqual(VIndexInt(VBorrow(result), 0), S("1"));
    ExpectValueStrEqual(VIndexInt(VBorrow(result), 1), S("2"));
    ExpectValueStrEqual(VIndexInt(result, 2), S("3"));
}

void TestExpand_5to1E1() {
    ExValues src = SLICE(
        ExValues,
        {MkIStrLit("1")}, {MkIStrLit("2")}, {MkIStrLit("3")},
        {MkIStrLit("4")}, {MkIStrLit("5")}
    );
    ExValues dst = SLICE(ExValues, {}, {{ .type = VExpand }}, {}, {});

    Error err = ExValuesAssign(NULL, dst, src);
    ExpectNoError(err);

    ExpectValueStrEqual(IDX(dst, 0).v, S("1"));
    ExpectValueStrEqual(IDX(dst, 3).v, S("5"));

    Value result = MTake(&dst.a[2]);
    ExpectISizeEqual(VLen(result), 3);

    ExpectValueStrEqual(VIndexInt(VBorrow(result), 0), S("2"));
    ExpectValueStrEqual(VIndexInt(VBorrow(result), 1), S("3"));
    ExpectValueStrEqual(VIndexInt(result, 2), S("4"));
}

void TestExpand_5Eto1E1() {
    ExValues src = SLICE(ExValues, {{ .type = VExpand }}, {});
    src.a[1].v = MustParse("[\"1\", \"2\", \"3\", \"4\", \"5\"]");

    ExValues dst = SLICE(ExValues, {}, {{ .type = VExpand }}, {}, {});

    Error err = ExValuesAssign(NULL, dst, src);
    ExpectNoError(err);

    ExpectValueStrEqual(IDX(dst, 0).v, S("1"));
    ExpectValueStrEqual(IDX(dst, 3).v, S("5"));

    Value result = MTake(&dst.a[2]);
    ExpectISizeEqual(VLen(result), 3);

    ExpectValueStrEqual(VIndexInt(VBorrow(result), 0), S("2"));
    ExpectValueStrEqual(VIndexInt(VBorrow(result), 1), S("3"));
    ExpectValueStrEqual(VIndexInt(VBorrow(result), 2), S("4"));

    if (current->failed) {
        Printf("src = %v\n", &ExValuesTI, &src);
        Printf("dst = %v\n", &ExValuesTI, &dst);
        Printf("res = %v\n", &ValueTI, &result);
    }
    VRelease(result);
}

void TestExpand_22to1E1() {
    ExValues src = SLICE(ExValues, {{ .type = VExpand }}, {}, {{ .type = VExpand }}, {});
    src.a[1].v = MustParse("[\"1\", \"2\"]");
    src.a[3].v = MustParse("[\"3\", \"4\"]");

    ExValues dst = SLICE(ExValues, {}, {{ .type = VExpand }}, {}, {});

    Error err = ExValuesAssign(NULL, dst, src);
    ExpectNoError(err);

    ExpectValueStrEqual(IDX(dst, 0).v, S("1"));
    ExpectValueStrEqual(IDX(dst, 3).v, S("4"));

    Value result = MTake(&dst.a[2]);
    ExpectISizeEqual(VLen(result), 2);

    ExpectValueStrEqual(VIndexInt(VBorrow(result), 0), S("2"));
    ExpectValueStrEqual(VIndexInt(result, 1), S("3"));
}
