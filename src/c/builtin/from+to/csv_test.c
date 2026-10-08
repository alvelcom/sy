// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "testing/testing_value.h"

void TestColonCSV() {
    Value colonCSV(Zone *z, CONSUME Value in);

    Value csv = MkStr(NULL, S("1,20,40,\"ohwow,,amazing\",50000"));
    Value out = colonCSV(NULL, csv);
    ExpectValueStrEqual(VIndexInt(VBorrow(out), 1), S("20"));
    ExpectValueStrEqual(VIndexInt(out, 3), S("ohwow,,amazing"));
}

