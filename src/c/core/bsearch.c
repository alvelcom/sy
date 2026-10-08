// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/bsearch.h"
#include "core/fmt.h"

T2(i32, u32) BSearchU32Lookup(BSearchU32 bheap, u32 target) {
    const i32 B = ARRAY_LEN(bheap.a[0].key);
    const i32 B1 = B+1;

    i32 p = 0;
    i32 layer = 0;
    u32 lastNum = 0;
    while (p < bheap.len) {
        BSearchU32Node *node = &bheap.a[p];
        i32 i = 0;
        for (; i < B && target >= node->key[i]; i++) {
            lastNum = node->key[i];
        }
        p = B1 * p + i + 1;
        layer = B1 * layer + 1;
    }
    /* Printf("BSearchU32Lookup(0x%X) -> (%d, 0x%X)\n", target, p-layer, lastNum); */
    return (T2(i32, u32)){
        p - layer,
        lastNum,
    };
}

