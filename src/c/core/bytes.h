// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/simd.h"
#include "core/str.h"

void FixedBytesAppendRune(Bytes *b, rune r);

static always_inline Bytes NewBytes(isize len, isize cap) {
    assert(len <= cap);
    cap = ROUNDUP((isize)32, cap);
    char *ptr = aligned_alloc(32, cap);
    assert(ptr);
    return (Bytes){ ptr, len, cap };
}

static inline void BytesGrow(Bytes *dst, isize target) {
    if (dst->cap >= target) {
        return;
    }

    target = ROUNDUP(32, target);
    isize cap = MAX(dst->cap * 2, target);
    char *ptr = aligned_alloc(32, cap);
    if (dst->len > 0) {
        memcpy(ptr, dst->a, (usize)dst->len);
    }
    free(dst->a);
    dst->a = ptr;
    dst->cap = cap;
}

static always_inline void FixedBytesWrite(Bytes *into, Bytes from) {
    if (into->cap - into->len < from.len) {
        Panicf(
            "not enough space to append to (%p, %zd, %zd) from (%p, %zd)",
            into->a, into->len, into->cap,
            from.a, from.len
        );
    }
    if (from.len > 0) {
        memcpy(into->a + into->len, from.a, from.len);
    }
    into->len += from.len;
}

static always_inline void BytesWrite(Bytes *dst, Bytes from) {
    if ((bool)dst->a != (bool)dst->cap) {
        Panicf(
            "invalid dst buffer: {%p, %zd, %zd}\n",
            dst->a, dst->len, dst->cap
        );
    }
    BytesGrow(dst, dst->len + from.len);
    FixedBytesWrite(dst, from);
}

static inline isize BytesIndexByte(Bytes haystack, u8 needle) {
    return StrIndexByte(BytesToStr(haystack), needle);
}
static inline isize BytesLastIndexByte(Bytes haystack, u8 needle) {
    return StrLastIndexByte(BytesToStr(haystack), needle);
}

static inline i8 Byte16IndexByte(Bytes haystack, u8 needle) {
    assume(haystack.len >= 16);

    u8x16 data = u8x16LoadU(haystack.a);
    u16 mask = u8x16EqualMask(data, u8x16Init(needle));
    return mask ? __builtin_ctz(mask) : -1;
}

// test if `child`'s addresses are inside `parent`
static always_inline bool BytesInsideOf(Bytes parent, Bytes child) {
    return parent.a <= child.a && child.a + child.len <= parent.a + parent.cap;
}
