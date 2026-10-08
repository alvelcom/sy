// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

/*
 * Hash functions for distribution hashing. Do not use it for cryptography.
 */
#pragma once

#include "core/prelude.h"
#include "core/io.h"

extern u128 HashSeed;

u128 Hash(Bytes   b, u128 chain) PURE;
u128 Hash32(u32   x, u128 chain) PURE;
u128 Hash64(u64   x, u128 chain) PURE;
u128 Hash128(u128 x, u128 chain) PURE;

u128 HashCombine(u128 a, u128 b) PURE;

static always_inline u32 HashStr(Str s) { return Hash(StrToBytes(s), HashSeed).low; }

/*
 * Hash Writer for hash streaming
 */
typedef struct ALIGN_CACHE_LINE {
    char _opaque_data_[512 + 64];
} Hasher;

IMPLEMENT_PROTO(DirectWriter, HashDirectWriter, Hasher);

DirectWriter MkHashWriter(Hasher *p, u128 chain);
u128 HasherDigest(Hasher *p);

/*
 * Order-independent hasher for hashing unordered collections
 */
typedef struct {
    u128 a;
    u128 b;
    u64  c;
    u64  count;
} MultiSetHasher;
static_assert(sizeof(MultiSetHasher) == 16 * 3);

/*
static always_inline void MultiSetHash(MultiSetHasher *state, u128 h) {
    state->a.low  ^= h.low;
    state->a.high ^= h.high;
    state->b.low  += __builtin_stdc_rotate_left(h.low,  13);
    state->b.high += __builtin_stdc_rotate_left(h.high, 17);
    state->c      += (h.low ^ h.high) * 0x25263c73970af40f;
    state->count++;
}
*/

static always_inline u128 MultiSetHasherDigest(MultiSetHasher *state, u128 chain) {
    return Hash((Bytes){ (void *)state, sizeof(MultiSetHasher) }, chain);
}
