// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/bufread.h"
#include "core/defer.h"

Bytes readTillByteCold(Reader r, u8 needle, Bytes *buf, Error *err) {
    Bytes out = *buf;
    for (;;) {
        Bytes space = *r.self;
        isize idx = BytesIndexByte(space, needle);
        if (idx >= 0) {
            Bytes found = SUBSLICE(space, 0, idx);
            *r.self = SHIFT(space, idx);
            if (out.len == 0) {
                return found;
            }

            BytesWrite(&out, found);
            *buf = out;
            return out;
        }

        BytesWrite(&out, space);
        *r.self = SHIFT(space, space.len);

        *err = ICALL(r, Fetch);
        if (err->tab) {
            *buf = out;
            return out;
        }
    }

    PANICF("not reachable");
}

Bytes ReadTillAnyByte2(Reader r, u8 a, u8 b, Bytes *buf, Error *err) {
    return ReadTillAnyByte3(r, a, a, b, buf, err);
}

Bytes ReadTillAnyByte3(Reader r, u8 a, u8 b, u8 c, Bytes *buf, Error *err) {
    Bytes tmp = *buf;
    for (;;) {
        Bytes space = *r.self;
        isize idx = StrIndexByte3(BytesToStr(space), a, b, c);
        if (idx >= 0) {
            Bytes found = SUBSLICE(space, 0, idx);
            *r.self = SHIFT(space, idx);
            if (tmp.len == 0) {
                return found;
            }

            BytesWrite(&tmp, found);
            *buf = tmp;
            return tmp;
        }

        BytesWrite(&tmp, space);
        *r.self = SHIFT(tmp, space.len);

        *err = ICALL(r, Fetch);
        if (err->tab) {
            *buf = tmp;
            return tmp;
        }
    }

    PANICF("not reachable");
}

static Bytes trimLastR(Bytes s) {
    if (s.len && LAST(s) == '\r') {
        s.len--;
    }
    return s;
}

Error ReaderAppendNextLine(Reader r, Bytes *buf) {
    for (;;) {
        Bytes space = *r.self;
        isize pos = BytesIndexByte(space, '\n');
        if (pos >= 0) {
            BytesWrite(buf, trimLastR(SUBSLICE(space, 0, pos)));
            READER_ADVANCE(r, pos + 1);
            return NoError;
        }

        BytesWrite(buf, space);
        READER_ADVANCE(r, space.len);

        Error err = ICALL(r, Fetch);
        if (err.tab) {
            return buf->len ? ErrSkip(err, ErrEOF) : err;
        }
    }
}

Error ReaderExpect(Reader r, Bytes seq) {
    Bytes space = *r.self;
    if (likely(space.len >= seq.len && 0 == memcmp(space.a, seq.a, seq.len))) {
        *r.self = SHIFT(space, seq.len);
        return NoError;
    }

    Bytes left = seq;
    for (;;) {
        isize len = MIN(left.len, space.len);
        if (0 != memcmp(space.a, left.a, len)) {
            Bytes got = {};
            defer { free(got.a); }
            BytesWrite(&got, SUBSLICE(seq, 0, seq.len - left.len));
            BytesWrite(&got, SLICE_TRUNCATE(left, left.len + 4));
            return Errorf(
                "reader", "expected %yq, but got %yq instead", seq, got
            );
        }
        *r.self = SHIFT(space, len);
        left = SHIFT(left, len);
        if (left.len == 0) {
            return NoError;
        }
        TRY(ICALL(r, Fetch));
        space = *r.self;
    }

    PANICF("not reachable");
}

u64 ParseU64(Reader r, Error *err) {
    u64 out = 0;
    for (i32 i = 0; ; i++) {
        u8 next = ReaderPeekChar(r, err);
        if (err->tab) {
            if (ErrEq(*err, ErrEOF)) {
                *err = NoError;
            }
            if (!i && !err->tab) {
                *err = Errorf("parse", "can't parse an integer: empty string");
            }
            return out;
        }

        if ('0' <= next && next <= '9') {
            READER_ADVANCE(r, 1);

            u64 result = out*10 + (next - '0');
            if (result < out) {
                *err = Errorf("parse", "integer is too big to parse");
                return 0;
            }
            out = result;
            continue;
        }
        if (i > 0) {
            break;
        }

        char c[16];
        c[0] = (u8)next;
        *err = Errorf(
            "parse", "can't parse an integer: bad symbol %q (0x%02X)",
            (Str){ c, 1 }, next
        );
        return 0;
    }
    return out;
}

i64 ParseI64(Reader r, Error *err) {
    i8 sign = 1;
    if ('-' == ReaderPeekChar(r, err)) {
        sign = -1;
        READER_ADVANCE(r, 1);
    } else if ('+' == ReaderPeekChar(r, err)) {
        READER_ADVANCE(r, 1);
    }
    u64 num = ParseU64(r, err);
    if (err->tab) {
        return 0;
    }
    if (sign == 1 && unlikely(num > (u64)INT64_MAX)) {
        *err = Errorf("parse", "number is too big");
        return 0;
    }
    if (sign == -1 && unlikely(num > (u64)(INT64_MAX) + 1)) {
        *err = Errorf("parse", "negative number is too big");
        return 0;
    }
    return (i64)sign * (i64)num;
}

f64 ParseF64(Reader r, Error *err) {
    /*
     * TODO: adapt/port fast_float library
     */
    f64 out = 0;
    f64 sign = 1;

    // parse integer part
    for (i32 i = 0; ; i++) {
        i16 next = ReaderPeekChar(r, err);
        if (likely('0' <= next && next <= '9')) {
            out = out * 10 + (f64)(next - '0');
            READER_ADVANCE(r, 1);
        } else if (next == '.') {
            i--;
            READER_ADVANCE(r, 1);
            break;
        } else if (i == 0 && next == '-') {
            sign = -1;
            i--;
            READER_ADVANCE(r, 1);
        } else if (i == 0 && next == '+') {
            // nop
            i--;
            READER_ADVANCE(r, 1);
        } else if (i > 0) {
            if (ErrEq(*err, ErrEOF)) {
                *err = NoError;
            }
            return sign * out;
        } else if (err->tab) {
            return 0;
        } else {
            char c = (u8)next;
            *err = Errorf(
                "parse", "can't parse a float: bad symbol %q (0x%02X)",
                (Str){ &c, 1 }, next
            );
            return 0;
        }
    }


    // parse decimal part
    f64 decimal = 0;
    f64 power = 0.1;
    for (;;) {
        i16 next = ReaderPeekChar(r, err);
        if (likely('0' <= next && next <= '9')) {
            decimal += power * (f64)(next - '0');
            power *= 0.1;
            READER_ADVANCE(r, 1);
        } else if ('e' == next || 'E' == next) {
            NOT_IMPLEMENTED();
        } else {
            if (ErrEq(*err, ErrEOF)) {
                *err = NoError;
            }
            return sign * out + decimal;
        }
    }
}

bool ParseBool(Reader r, Error *err);

Error HexDigit(unsigned char c, i32 *result) {
    switch (c) {
    case '0'...'9': *result = c - '0' + 0x0; return NoError;
    case 'A'...'F': *result = c - 'A' + 0xA; return NoError;
    case 'a'...'f': *result = c - 'a' + 0xA; return NoError;
    default:
        return Errorf("hex", "not a hex digit: '%c' (0x%02X)", c, c);
    }
}
