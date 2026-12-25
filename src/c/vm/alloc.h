// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "value.h"

typedef struct Zone Zone;
TYPE_INFO_PROTO(Zone);

Zone *NewZone();
void FreeZone(Zone *z);

Values ZValues(Zone *z, i32 cap);
StrBuf ZStrBuf(Zone *z, i32 size);
Bytes  ZBytes (Zone *z, i32 size);

__attribute__ ((malloc))
void   *ZMalloc(Zone *z, i32 size);

__attribute__ ((malloc))
Stored *ZAlloc(Zone *z, ValueType type, i32 minBodySize);

__attribute__ ((malloc))
Stored *ZAllocNoZero(Zone *z, ValueType type, i32 minBodySize);

__attribute__ ((malloc))
Stored *ZCloneNormal(Zone *z, ValueType type, Stored *s);

void ZZeroTail(Stored *s, void *begin);
void ZFree(Stored *v);
void ZFreeAny(void *v);

#define ZSIZEOF(x) ({                           \
    static_assert(                              \
        (sizeof(x) & (ValueSize - 1)) == 0,     \
        "ZSIZEOF: " #x " must be 16 byte aligned "  \
    );                                          \
    sizeof(x)/ValueSize - 1;                    \
})

#define ZOFFSETOF(s, f) ({                      \
    static_assert(                              \
        (offsetof(s, f) & (ValueSize - 1)) == 0,\
        "ZALIGNOF: " #f " of " #s " must be 16 byte aligned" \
    );                                          \
    offsetof(s, f) / ValueSize - 1;             \
})

#define ZVALUES_APPEND(z, slice, element) APPEND(slice, element)
#define ZBYTES_APPEND(z, bytes, element) APPEND(bytes, element)

#define ZVALUES_LEN(slice) (MAX((i32)0, (slice).len - 1))
#define ZBYTES_LEN(bytes)  (MAX((isize)0, (bytes).len - 16))
