// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/prelude.h"

// vim: nowrap

typedef struct ALIGN16 {
    u8 a[16];
} u8x16;

typedef struct ALIGN16 {
    u32 a[4];
} u32x4;

typedef struct ALIGN16 {
    u64 a[2];
} u64x2;

typedef union {
    u8x16 u8x16;
    u32x4 u32x4;
    u64x2 u64x2;
    u128  u128;
} SIMD128;

#define SIMDFOR(t, v) ({                                \
    t out;                                              \
    for (i32 i = 0; i < ARRAY_LEN(out.a); i++)          \
        out.a[i] = (v);                                 \
    out;                                                \
})

static always_inline u8 u8SubSat(u8 a, u8 b) { return a >= b ? a - b : 0; }

/*
 * u8x16
 */
static always_inline void u8x16Store (void *p, u8x16 v) { *(u8x16 *)p = v; }
static always_inline void u8x16StoreU(void *p, u8x16 v) { memcpy(p, v.a, 16); }
static always_inline u8x16 u8x16Load (const void *p)    { return *(u8x16 *)p; }
static always_inline u8x16 u8x16LoadU(const void *p) {
    u8x16 out;
    memcpy(out.a, p, 16);
    return out;
}
static inline u8x16 __attribute__((no_sanitize("address"))) u8x16LoadUnsafe(const void *p) {
    u8x16 out;
    memcpy(out.a, p, 16);
    return out;
}

static always_inline u32x4 u8x16Cast_u32x4(u8x16 v) { return ((SIMD128){ .u8x16 = v }).u32x4; }
static always_inline u64x2 u8x16Cast_u64x2(u8x16 v) { return ((SIMD128){ .u8x16 = v }).u64x2; }
static always_inline u8x16 u128Cast_u8x16(u128 v)   { return ((SIMD128){ .u128  = v }).u8x16; }

static always_inline u8x16 u8x16Zero   ()                 { return (u8x16){}; }
static always_inline u8x16 u8x16Init   (u8 single)        { return SIMDFOR(u8x16, single); }
static always_inline u8x16 u8x16And    (u8x16 a, u8x16 b) { return SIMDFOR(u8x16, a.a[i] & b.a[i]);  }
static always_inline u8x16 u8x16AndNot (u8x16 a, u8x16 b) { return SIMDFOR(u8x16, a.a[i] & ~b.a[i]); }
static always_inline u8x16 u8x16Or     (u8x16 a, u8x16 b) { return SIMDFOR(u8x16, a.a[i] | b.a[i]);  }
static always_inline u8x16 u8x16Equal  (u8x16 a, u8x16 b) { return SIMDFOR(u8x16, a.a[i] == b.a[i] ? 0xFF : 0); }
static always_inline u8x16 u8x16Greater(u8x16 a, u8x16 b) { return SIMDFOR(u8x16, a.a[i] > b.a[i] ? 0xFF : 0); }
static always_inline u8x16 u8x16SubSat (u8x16 a, u8x16 b) { return SIMDFOR(u8x16, u8SubSat(a.a[i], b.a[i]));    }

static always_inline u8x16 u8x16GreaterOrEqual(u8x16 a, u8x16 b) {
    return SIMDFOR(u8x16, a.a[i] >= b.a[i] ? 0xFF : 0);
}

static always_inline u8x16 u8x16Set(u8x16 v, u8 value, u8 n) {
    v.a[n] = value;
    return v;
}

static always_inline u8x16 u8x16ShiftLeft(u8x16 v, u8 n) {
    u8x16 out = {};
    for (i32 i = 0; i < 16 - n; i++) {
        out.a[i + n] = v.a[i];
    }
    return out;
}
static always_inline u8x16 u8x16ShiftRight(u8x16 v, u8 n) {
    u8x16 out = {};
    for (i32 i = 0; i < 16 - n; i++) {
        out.a[i] = v.a[i + n];
    }
    return out;
}
static always_inline u16 u8x16Mask(u8x16 v) {
    u16 mask = 0;
    for (i32 i = 0; i < 16; i++) {
        mask |= v.a[i] >> 7 << i;
    }
    return mask;
}
static always_inline u16 u8x16CTZ(u8x16 v) {
    for (u16 i = 0; i < 16; i++) {
        if (v.a[i]) {
            return i;
        }
    }
    return 16;
}

static always_inline u16 u8x16CLZ(u8x16 v) {
    for (u16 i = 0; i < 16; i++) {
        if (v.a[16 - i]) {
            return i;
        }
    }
    return 16;
}

static always_inline bool u8x16IsZero(u8x16 a) {
    u64x2 tmp = u8x16Cast_u64x2(a);
    return !tmp.a[0] && !tmp.a[1];
}

static always_inline u16 u8x16EqualMask(u8x16 a, u8x16 b) {
    return u8x16Mask(u8x16Equal(a, b));
}

#define MASK_u8x16(m) (const u8x16){{           \
    ((m >>  0) & 1) * (u64)0xFF,                \
    ((m >>  1) & 1) * (u64)0xFF,                \
    ((m >>  2) & 1) * (u64)0xFF,                \
    ((m >>  3) & 1) * (u64)0xFF,                \
    ((m >>  4) & 1) * (u64)0xFF,                \
    ((m >>  5) & 1) * (u64)0xFF,                \
    ((m >>  6) & 1) * (u64)0xFF,                \
    ((m >>  7) & 1) * (u64)0xFF,                \
    ((m >>  8) & 1) * (u64)0xFF,                \
    ((m >>  9) & 1) * (u64)0xFF,                \
    ((m >> 10) & 1) * (u64)0xFF,                \
    ((m >> 11) & 1) * (u64)0xFF,                \
    ((m >> 12) & 1) * (u64)0xFF,                \
    ((m >> 13) & 1) * (u64)0xFF,                \
    ((m >> 14) & 1) * (u64)0xFF,                \
    ((m >> 15) & 1) * (u64)0xFF,                \
}}

extern const u8x16 u8x16LeftMask[16];
extern const u8x16 u8x16RightMask[16];

/*
 * u32x4
 */
static always_inline u32x4 u32x4Load(void *p)             { return *(u32x4 *)p; }
static always_inline u32x4 u32x4Init(u32 single)          { return SIMDFOR(u32x4, single); }
static always_inline u32x4 u32x4Zero()                    { return (u32x4){}; }
static always_inline u32x4 u32x4Greater(u32x4 a, u32x4 b) { return SIMDFOR(u32x4, a.a[i] > b.a[i] ? 0xFFFFFFFF : 0); }

static always_inline u8x16 u32x4Cast_u8x16(u32x4 v) { return ((SIMD128){ .u32x4 = v }).u8x16; }
static always_inline u128  u32x4Cast_u128(u32x4 v)  { return ((SIMD128){ .u32x4 = v }).u128; }
static always_inline u32x4 u128Cast_u32x4(u128 v)   { return ((SIMD128){ .u128  = v }).u32x4; }
