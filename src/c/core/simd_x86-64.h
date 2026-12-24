// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include <emmintrin.h>
#include <smmintrin.h>

#include "core/prelude.h"

typedef __m128i u8x16;

#define u8x16Load(p)                _mm_load_si128((const __m128i *)(p))
#define u8x16LoadU(p)               _mm_loadu_si128((const __m128i *)(p))
#define u8x16Store(p, v)            _mm_store_si128((__m128i *)(p), v)
#define u8x16StoreU(p, v)           _mm_storeu_si128((__m128i *)(p), v)
#define u8x16Zero()                 _mm_setzero_si128()
#define u8x16Init(single)           _mm_set1_epi8(single)
#define u8x16Set(vec, value, pos)   _mm_insert_epi8(vec, value, pos)
#define u8x16And(a, b)              _mm_and_si128(a, b)
#define u8x16AndNot(a, b)           _mm_andnot_si128(b, a)  // a &~ b
#define u8x16Or(a, b)               _mm_or_si128(a, b)
#define u8x16SubSat(a, b)           _mm_subs_epu8(a, b)
#define u8x16Equal(a, b)            _mm_cmpeq_epi8(a, b)
#define u8x16GreaterOrEqual(a, b)   _mm_cmpeq_epi8(_mm_max_epu8(a, b), a)
#define u8x16Mask(a)                _mm_movemask_epi8(a)
#define u8x16Cast_u32x4(v)          (v)

static always_inline u128 u8x16Cast_u128(u8x16 v) {
    return (u128){ v[0], v[1] };
}
static always_inline u8x16 u128Cast_u8x16(u128 v) {
    return (u8x16){ v.low, v.high };
}

#define MASK_u8x16(m) (const u8x16){            \
    ((m >>  0) & 1) * ((u64)0xFF << 8*0) |      \
    ((m >>  1) & 1) * ((u64)0xFF << 8*1) |      \
    ((m >>  2) & 1) * ((u64)0xFF << 8*2) |      \
    ((m >>  3) & 1) * ((u64)0xFF << 8*3) |      \
    ((m >>  4) & 1) * ((u64)0xFF << 8*4) |      \
    ((m >>  5) & 1) * ((u64)0xFF << 8*5) |      \
    ((m >>  6) & 1) * ((u64)0xFF << 8*6) |      \
    ((m >>  7) & 1) * ((u64)0xFF << 8*7) ,      \
    ((m >>  8) & 1) * ((u64)0xFF << 8*0) |      \
    ((m >>  9) & 1) * ((u64)0xFF << 8*1) |      \
    ((m >> 10) & 1) * ((u64)0xFF << 8*2) |      \
    ((m >> 11) & 1) * ((u64)0xFF << 8*3) |      \
    ((m >> 12) & 1) * ((u64)0xFF << 8*4) |      \
    ((m >> 13) & 1) * ((u64)0xFF << 8*5) |      \
    ((m >> 14) & 1) * ((u64)0xFF << 8*6) |      \
    ((m >> 15) & 1) * ((u64)0xFF << 8*7)        \
}

static u8x16 __attribute__((unused, no_sanitize("thread"))) u8x16LoadUnsafe(
    const void *p
) {
    return _mm_loadu_si128((const __m128i *)p);
}

static always_inline u8x16 u8x16ShiftLeft(u8x16 src, i8 shiftBytes) {
    static const ALIGN16 i8 shift_table[32] = {
        -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
         0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15,
    };

    u8x16 mask = _mm_loadu_si128((const __m128i*)(shift_table + 16 - shiftBytes));
    return _mm_shuffle_epi8(src, mask);
}

static always_inline u8x16 u8x16ShiftRight(u8x16 src, i8 shiftBytes) {
    static const ALIGN16 i8 shift_table[32] = {
         0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15,
        -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    };

    u8x16 mask = _mm_loadu_si128((const __m128i*)(shift_table + shiftBytes));
    return _mm_shuffle_epi8(src, mask);
}

static always_inline bool u8x16IsZero(u8x16 a) {
    return _mm_movemask_epi8(a) == 0;
}

static always_inline u16 u8x16EqualMask(u8x16 a, u8x16 b) {
    return (u16)_mm_movemask_epi8(_mm_cmpeq_epi8(a, b));
}

static always_inline u8 u8x16CTZ(u8x16 a) {
    return __builtin_ctz((u16)_mm_movemask_epi8(a));
}

static always_inline u8 u8x16CLZ(u8x16 a) {
    return __builtin_clz((u32)_mm_movemask_epi8(a)) - 16;
}

extern const u8x16 u8x16LeftMask[16];
extern const u8x16 u8x16RightMask[16];

typedef __m128i u32x4;
#define u32x4Load(p)                _mm_load_si128((const __m128i *)(p));
#define u32x4Init(single)           _mm_set1_epi32(single)
#define u32x4Zero()                 _mm_setzero_si128()
#define u32x4Greater(a, b)          _mm_cmpgt_epi32(a, b)
#define u32x4Cast_u8x16(v)          (v)
#define u32x4Cast_u128(v)           u8x16Cast_u128(u32x4Cast_u8x16(v))
#define u128Cast_u32x4(v)           u8x16Cast_u32x4(u128Cast_u8x16(v))
