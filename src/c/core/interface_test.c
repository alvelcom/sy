// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "testing/testing.h"

#include "core/io.h"

void TestCast() {
    Interface iface = *(Interface *)(void *)&StdOut;
   
    DirectWriter w = AS(iface, DirectWriter);
    ExpectPtrEqual(w.tab, StdOut.tab);
    ExpectPtrEqual(w.self, StdOut.self);

    Reader r = AS(iface, Reader);
    ExpectPtrEqual(r.tab, NULL);
    ExpectPtrEqual(r.self, NULL);
}
