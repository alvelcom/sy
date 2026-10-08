// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <unistd.h>

#include "core/defer.h"
#include "core/io.h"
#include "core/buffered_io.h"
#include "testing/testing.h"


static Str longStr = S("This is a reasonable long string to make sure everything works");

void TestStrReader() {
    Bytes tmp = LOCAL(Bytes, 64);

    Reader r = MkIface(StrReader, &((struct StrReader){
        .s = longStr,
        .maxReadSize = 10,
    }));

    Error err = ICALL(r, Read, &tmp);
    ExpectNoError(err);
    ExpectStrEqual(BytesToStr(tmp), S("This is a "));
    tmp.len = 0;

    err = ICALL(r, Read, &tmp);
    ExpectNoError(err);
    ExpectStrEqual(BytesToStr(tmp), S("reasonable"));
    tmp.len = 0;

    err = ICALL(r, Read, &tmp);
    ExpectNoError(err);
    ExpectStrEqual(BytesToStr(tmp), S(" long stri"));

    ExpectISizeEqual(r.self->len, longStr.len - 3*10);
}
