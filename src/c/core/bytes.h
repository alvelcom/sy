// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/simd.h"
#include "core/str.h"

void FixedBytesAppendRune(Bytes *b, rune r);

static always_inline Bytes NewBytes(isize len, isize cap) {
    assert(len < cap);
    cap = ROUNDUP((isize)32, cap);
    char *ptr = aligned_alloc(32, cap);
    assert(ptr);
    return (Bytes){ ptr, len, cap };
}

static inline Bytes BytesAppend(Bytes into, Bytes from) {
    if (unlikely(labs(into.cap) - into.len < from.len)) {
        assert((bool)into.a == (bool)into.cap); // fail to modify constant slices
        usize target = ROUNDUP(32, into.len + from.len);
        usize cap = MAX((usize)into.cap * 2, target);
        char *ptr = aligned_alloc(32, cap);
        if (into.len > 0) {
            memcpy(ptr, into.a, (usize)into.len);
        }
        if (into.cap > 0) {
            free(into.a);
        }
        into = (Bytes){ ptr, into.len, (isize)cap };
    }
    if (from.len) {
        memcpy(into.a + into.len, from.a, (usize)from.len);
    }
    return (Bytes){ into.a, into.len + from.len, into.cap };
}

static always_inline void BytesWrite(Bytes *into, Bytes from) {
    *into = BytesAppend(*into, from);
}

static always_inline void FixedBytesWrite(Bytes *into, Bytes from) {
    if (into->cap - into->len < from.len) {
        Panicf(
            "not enough space to append to (%p, %zd, %zd) from (%p, %zd)",
            into->a, into->len, into->cap,
            from.a, from.len
        );
    }
    memcpy(into->a + into->len, from.a, from.len);
    into->len += from.len;
}

static inline isize BytesIndexByte(Bytes haystack, u8 needle) {
    return StrIndexByte(BytesToStr(haystack), needle);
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
