// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "alloc.h"

#include <string.h>

struct Zone {};

TYPE_INFO_FIELDS(Zone)
END_TYPE_INFO_FIELDS

Zone *NewZone()         { return NULL; }
void  FreeZone(Zone *z) { }

void *ZMalloc(Zone *z, i32 size) {
    assert((size & 1) == 0);

    isize n = (isize)size*ValueSize;
    return aligned_alloc(2*ValueSize, n);
}

Values ZValues(Zone *z, i32 cap) {
    cap = (1 + cap) & ~1;
    return (Values){ ZMalloc(z, cap), 1, cap };
}

StrBuf ZStrBuf(Zone *z, i32 size) {
    i32 cap = 1 + (size + ValueSize - 1) / ValueSize;
    cap = (1 + cap) & ~1;
    return (StrBuf){ ZMalloc(z, cap), ValueSize, ValueSize * cap }; 
}

Bytes ZBytes(Zone *z, i32 size) {
    i32 cap = 1 + (size + ValueSize - 1) / ValueSize;
    cap = (1 + cap) & ~1;
    return (Bytes){ ZMalloc(z, cap), ValueSize, ValueSize * cap }; 
}

Stored *ZAllocNoZero(Zone *z, ValueType type, i32 minBodySize) {
    usize size = ROUNDUP(2u, (u32)minBodySize + 1u);
    Stored *out = aligned_alloc(2 * ValueSize, size * ValueSize);
    *out = (Stored){
        .refCounter = 1,
        .size = MUST(_ < INT32_MAX, size - 1),
    };
    return out;
}

Stored *ZAlloc(Zone *z, ValueType type, i32 minSize) {
    Stored *out = ZAllocNoZero(z, type, minSize);
    memset(&out->a, 0, out->size * ValueSize);
    return out;
}

void ZZeroTail(Stored *s, void *begin) {
    void *end = &s->a[s->size];
    memset(begin, 0, end - begin);
}

void ZFree(Stored *s) {
    free(s);
}

void ZFreeAny(void *v) {
    free(v);
}
