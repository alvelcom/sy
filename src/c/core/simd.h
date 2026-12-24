// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#if defined(__x86_64__)
#   include "core/simd_x86-64.h"
#else
#   include "core/simd_fallback.h"
#endif

#include "core/fmt.h"

typedef u8x16 (*Byte16Func)(void *restrict self, register u8x16 in);

static always_inline isize BytesIndexFunc(
    Bytes in, Byte16Func func, void *funcSelf
) {
    if (in.len <= 0) {
        return -1;
    }

    // Str and Bytes should be always 16-byte alligned, which means it's
    // safe to touch the same 16-byte block, even after .len.

    if (in.len < 16) {
        u8 start = (u8)(uintptr_t)in.a & 0xF;
        u8 end   = start + (u8)in.len;
        u8x16 block;
        u16 mask;
        if (end <= 16) {
            block = u8x16Load((void *)((uintptr_t)in.a & ~0xF));
            mask = ((u32)1 << end) - (1 << start);
        } else {
            block = u8x16LoadU(in.a);
            mask = (1 << in.len) - 1;
            start = 0;
        }
        mask &= u8x16Mask(func(funcSelf, block));
        return mask ? __builtin_ctz(mask) - start : -1;
    }

    u8x16 result = func(funcSelf, u8x16LoadU(in.a));
    if (!u8x16IsZero(result)) {
        return u8x16CTZ(result);
    }

    isize i = 16 - ((u8)(uintptr_t)in.a & 0xF);
    for (; i < in.len - 16; i += 16) {
        result = func(funcSelf, u8x16Load(&in.a[i]));
        if (!u8x16IsZero(result)) {
            return u8x16CTZ(result) + i;
        }
    }

    i = in.len - 16;
    result = func(funcSelf, u8x16LoadU(&in.a[i]));
    return u8x16IsZero(result) ? -1 : u8x16CTZ(result) + i;
}

static always_inline isize BytesLastIndexFunc(
    Bytes in, Byte16Func func, void *funcSelf
) {
    if (in.len <= 0) {
        return -1;
    }

    // Str and Bytes should be always 16-byte alligned, which means it's
    // safe to touch the same 16-byte block, even after .len.

    if (in.len < 16) {
        u8 start = (u8)(uintptr_t)in.a & 0xF;
        u8 end   = start + (u8)in.len;
        u8x16 block;
        u16 mask;
        if (end <= 16) {
            block = u8x16Load((void *)((uintptr_t)in.a & ~0xF));
            mask = ((u32)1 << end) - ((u32)1 << start);
        } else {
            block = u8x16LoadU(in.a);
            mask = (1 << in.len) - 1;
            start = 0;
        }
        mask &= u8x16Mask(func(funcSelf, block));
        return mask ? 31 - __builtin_clz((u32)mask) - start : -1;
    }

    isize i = in.len - 16;
    u8x16 result = func(funcSelf, u8x16LoadU(&in.a[i]));
    if (!u8x16IsZero(result)) {
        return 15 - u8x16CLZ(result) + i;
    }

    i -= ((uintptr_t)&in.a[i]) & 0xF;
    for (; i > 0; i -= 16) {
        result = func(funcSelf, u8x16Load(&in.a[i]));
        if (!u8x16IsZero(result)) {
            return 15 - u8x16CLZ(result) + i;
        }
    }

    result = func(funcSelf, u8x16LoadU(&in.a[0]));
    return u8x16IsZero(result) ? -1 : 15 - u8x16CLZ(result);
}
