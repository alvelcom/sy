// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/bytes.h"
#include "core/io.h"

#define READER_ADVANCE(r, idx) *(r).self = SHIFT(*(r).self, idx)

static always_inline u8 ReaderPeekChar(Reader r, Error *err) {
    if (unlikely(r.self->len == 0)) {
        Error tmp = ICALL(r, Fetch);
        if (tmp.tab && r.self->len > 0) {
            FREE(tmp);
        } else if (tmp.tab) {
            *err = tmp;
            return 0;
        }
    }

    return r.self->a[0];
}

static always_inline Bytes ReadTillByte(
    Reader r, u8 needle, Bytes *buf, Error *err
) {
    Bytes space = *r.self;
    if (likely(space.len >= 16 && buf->len == 0)) {
        i8 idx = Byte16IndexByte(space, needle);
        if (likely(idx >= 0)) {
            Bytes out = SUBSLICE(space, 0, idx);
            *r.self = SHIFT(space, idx);
            return out;
        }
    }

    Bytes readTillByteCold(Reader r, u8 needle, Bytes *buf, Error *err);
    return readTillByteCold(r, needle, buf, err);
}

Bytes ReadTillAnyByte2(Reader r, u8 a, u8 b, Bytes *buf, Error *err);
Bytes ReadTillAnyByte3(Reader r, u8 a, u8 b, u8 c, Bytes *buf, Error *err);

Error ReaderAppendNextLine(Reader r, Bytes *buf);

Error ReaderExpect(Reader r, Bytes seq);

u64  ParseU64(Reader r, Error *err);
i64  ParseI64(Reader r, Error *err);
f64  ParseF64(Reader r, Error *err);
bool ParseBool(Reader r, Error *err);

Error HexDigit(unsigned char c, i32 *result);
