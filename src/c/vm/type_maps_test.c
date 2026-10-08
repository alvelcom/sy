// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/defer.h"

#include "testing/testing_value.h"
#include "vm/value.h"

#include "vm/type_maps_proto.h"

void MapFormat(Value v, Writer w);

void TestHashMap() {
    MemValue m = { MkHashMap(NULL, 100) };
    defer { MClean(&m); }

    Error err = {};
    MemValuePtr ptr = VHashMapIndexUpdate(NULL, &m, MkIStrLit("tst1"), &err);
    ExpectNoError(err);
    MSet(ptr, MkIStrLit("ok!"));

    ptr = VHashMapIndexUpdate(NULL, &m, MkIStrLit("wow"), &err);
    ExpectNoError(err);
    MSet(ptr, MkIStrLit("yes"));

    ptr = VHashMapIndexUpdate(NULL, &m, MkIStrLit("wow"), &err);
    ExpectNoError(err);
    MSet(ptr, MkIStrLit("no"));

    {
        DECL_BUF_WRITER(buf, StdOut, 512);
        VTermWrite(m.v, buf);
    }

    ExpectValueStrEqual(VHashMapIndex(VBorrow(m.v), MkIStrLit("tst1")), S("ok!"));
    ExpectValueStrEqual(VHashMapIndex(VBorrow(m.v), MkIStrLit("wow")), S("no"));
}
