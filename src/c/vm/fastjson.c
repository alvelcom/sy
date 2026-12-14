// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <ctype.h>

#include "core/defer.h"
#include "core/bufread.h"

#include "vm/alloc.h"
#include "vm/value.h"

const static Str eofBracket = S("json ended unexpectedly, need closing ']'");
const static Str eofBrace   = S("json ended unexpectedly, need closing '}'");
const static Str eofColon   = S("json ended unexpectedly, need closing ':'");
const static Str eofQuote   = S("json ended unexpectedly, need closing '\"'");

#define RETURN(...) return (T2(Value, Error)){ __VA_ARGS__ }

static always_inline void eatSpaces(Reader r) {
    for (;;) {
        Bytes b = *r.self;
        isize i = 0;
        for (; i < b.len && isspace(b.a[i]); i++);
        if (likely(i < b.len)) {
            *r.self = SHIFT(b, i);
            return;
        }
        *r.self = SHIFT(b, b.len);
        Error err = ICALL(r, Fetch);
        if (err.tab) {
            FREE(err);
            return;
        }
    }
    PANICF("not reachable");
}

static Error mkUnexpectedError(Reader r, Str s) {
    Str joiner = S("");
    if (s.len) {
        joiner = S(", ");
    }
    Error err = {};
    unsigned char c = ReaderPeekChar(r, &err);
    FREE(err);

    Bytes context = SLICE_TRUNCATE(*r.self, 16);
    isize offset = (intptr_t)context.a & 0xF;
    context.a -= offset;
    context.len += offset;

    return Errorf(
        "json", "json: unexpected byte '%c' (0x%02x) in %yq%s%s",
        c, c, context, joiner, s
    );
}

static T2(Value, Error) parseJSON(Zone *z, Reader r);

static inline T2(Value, Error) parseStr(Zone *z, Reader r) {
    assert(r.self->a[0] == '"');
    READER_ADVANCE(r, 1);

    // fast path
    Bytes b = *r.self;
    isize pos = StrIndexByte3(BytesToStr(b), '\\', '"', '\n');
    if (pos >= 0 && pos < b.len && b.a[pos] == '"') {
        Str cut = BytesToStr(SUBSLICE(b, 0, pos));
        Value out = MkStr(z, cut);
        READER_ADVANCE(r, pos + 1);
        RETURN(out);
    }

    // slow path
    Bytes buf = ZBytes(z, MAX((isize)128 - ValueSize, pos));
    Bytes space = *r.self;
    for (;;) {
        isize i = 0;
        for (; i < space.len; i++) {
            switch ((u8)space.a[i]) {
            default:
                free(buf.a);
                RETURN({}, Errorf(
                    "json", "bad character 0x%02X", space.a[i]
                ));
            case 0x20 ... 0x21:
            case 0x23 ... 0x5B:
            case 0x5D ... 0xFF:
                APPEND(buf, space.a[i]);
                continue;
            case '"':
                Value out = MkStrFromBytes(buf);
                *r.self = SHIFT(space, i+1);
                RETURN(out);
            case '\\':
                if (i + 1 >= space.len) {
                    goto outOfLoop;
                }
                switch (space.a[i + 1]) {
                case '\"': i++; BytesWrite(&buf, B("\"")); continue;
                case '\\': i++; BytesWrite(&buf, B("\\")); continue;
                case '/':  i++; BytesWrite(&buf, B("/"));  continue;
                case 'b':  i++; BytesWrite(&buf, B("\b")); continue;
                case 'f':  i++; BytesWrite(&buf, B("\f")); continue;
                case 'n':  i++; BytesWrite(&buf, B("\n")); continue;
                case 'r':  i++; BytesWrite(&buf, B("\r")); continue;
                case 't':  i++; BytesWrite(&buf, B("\t")); continue;
                case 'u': {
                    if (i + 5 >= space.len) {
                        goto outOfLoop;
                    }
                    rune r = 0;
                    for (i32 j = 0; j < 4; j++) {
                        i32 result = 0;
                        Error err = HexDigit(space.a[i + j + 2], &result);
                        if (err.tab) {
                            free(buf.a);
                            RETURN({}, err);
                        }
                        r |= result << (4*(3 - j));
                    }
                    if (0xD800 <= r && r <= 0xDBFF) {
                        // handle a surrogate pair
                        if (i + 11 >= space.len) {
                            goto outOfLoop;
                        }
                        if (space.a[i + 6] != '\\' || space.a[i + 7] != 'u') {
                            free(buf.a);
                            RETURN({}, Errorf("json", "bad Unicode: expected low surrogate"));
                        }
                        rune low = 0;
                        for (i32 j = 0; j < 4; j++) {
                            i32 result = 0;
                            Error err = HexDigit(space.a[i + j + 8], &result);
                            if (err.tab) {
                                free(buf.a);
                                RETURN({}, err);
                            }
                            low |= result << (4*(3 - j));
                        }
                        if (low < 0xDC00 || 0xDFFF < low) {
                            free(buf.a);
                            RETURN({}, Errorf("json", "bad Unicode: bad low surrogate"));
                        }
                        r = 0x10000 + ((r - 0xD800)<<10) + (low - 0xDC00);
                        i += 6;
                    }
                    GROW(buf, buf.len + 4);
                    FixedBytesAppendRune(&buf, r);
                    i += 5;
                    continue;
                }
                default:
                    free(buf.a);
                    RETURN({}, Errorf(
                        "json", "bad escape '\\%c' (0x%02X)",
                        space.a[i], space.a[i]
                    ));
                }
            }
        }
outOfLoop:
        *r.self = SHIFT(space, i);
        Error err = ICALL(r, Fetch);
        space = *r.self;
        if (err.tab) {
            free(buf.a);
            if (ErrEq(err, ErrEOF)) {
                err = MkStaticError(eofQuote);
            }
            RETURN({}, err);
        }
        assert(space.len > 0);
    }
}

static inline T2(Value, Error) parseWord(Reader r) {
    Bytes prefix;
    Value out;
    Error err = {};
    u8 c = ReaderPeekChar(r, &err);
    switch (c) {
    case 't':
        prefix = B("true");
        out = MkBool(true);
        break;
    case 'f':
        prefix = B("false");
        out = MkBool(false);
        break;
    case 'n':
        prefix = B("null");
        out = MkNull;
        break;
    case 0:
        if (err.tab) {
            RETURN({}, err);
        }
        /* fallthrough */
    default:
        RETURN({}, mkUnexpectedError(r, S("")));
    }

    RETURN(out, ReaderExpect(r, prefix));
}

static inline T2(Value, Error) parseNum(Reader r)  {
    Error err = {};
    i64 base = ParseI64(r, &err);
    if (err.tab) {
        RETURN({}, err);
    }

    if (ReaderPeekChar(r, &err) != '.') {
        RETURN(MkInt(base), ErrSkip(err, ErrEOF));
    }

    f64 frac = ParseF64(r, &err);
    if (base < 0) {
        frac *= -1;
    }
    RETURN(MkFloat((f64)base + frac), err);
}

static inline T2(Value, Error) parseList(Zone *z, Reader r) {
    assert(r.self->a[0] == '[');
    READER_ADVANCE(r, 1);

    Value arr = MkEmptyList;
    Error err = {};
    for (;;) {
        eatSpaces(r);

        if (ReaderPeekChar(r, &err) == ']') {
            READER_ADVANCE(r, 1);
            RETURN(arr);
        }
        if (err.tab) {
            VRelease(arr);
            if (ErrEq(err, ErrEOF)) {
                err = MkStaticError(eofBracket);
            }
            RETURN({}, err);
        }

        T2(Value, Error) rec = parseJSON(z, r);
        err = rec._2;
        if (err.tab) {
            VRelease(arr);
            RETURN({}, err);
        }
        arr = VListAppend(z, arr, rec._1);

        eatSpaces(r);
        char c = ReaderPeekChar(r, &err);
        switch (c) {
        case ',':
            *r.self = SHIFT(*r.self, 1);
            continue;

        case ']':
            *r.self = SHIFT(*r.self, 1);
            RETURN(arr);

        case 0:
            VRelease(arr);
            RETURN({}, err);

        default:
            RETURN({}, mkUnexpectedError(r, S("expect closing ']' or ','")));
        }
    }
}

static inline T2(Value, Error) parseMap(Zone *z, Reader r)  {
    assert(r.self->a[0] == '{');
    READER_ADVANCE(r, 1);

    Error err = {};
    Value map = MkEmptyMap;
    for (;;) {
        eatSpaces(r);
        if (ReaderPeekChar(r, &err) == '}') {
            READER_ADVANCE(r, 1);
            RETURN(map);
        }
        if (err.tab) {
            VRelease(map);
            if (ErrEq(err, ErrEOF)) {
                err = MkStaticError(eofBrace);
            }
            RETURN({}, err);
        }

        T2(Value, Error) recKey = parseJSON(z, r);
        if (recKey._2.tab) {
            VRelease(map);
            RETURN({}, recKey._2);
        }

        eatSpaces(r);
        if (ReaderPeekChar(r, &err) != ':') {
            VRelease(map);
            if (ErrEq(err, ErrEOF)) {
                err = MkStaticError(eofColon);
            } else if (!err.tab) {
                err = mkUnexpectedError(r, S("expected ':' to separate key and value"));
            }
            RETURN({}, MkStaticError(eofColon));
        }
        READER_ADVANCE(r, 1);

        T2(Value, Error) recValue = parseJSON(z, r);
        if (recKey._2.tab) {
            VRelease(map);
            RETURN({}, recKey._2);
        }

        MMapSet(z, (MemValue *)&map, recKey._1, recValue._1);

        eatSpaces(r);
        char c = ReaderPeekChar(r, &err);
        switch (c) {
        case ',':
            *r.self = SHIFT(*r.self, 1);
            continue;
        case '}':
            *r.self = SHIFT(*r.self, 1);
            RETURN(map);

        case 0:
            if (err.tab) {
                VRelease(map);
                if (ErrEq(err, ErrEOF)) {
                    err = MkStaticError(eofBrace);
                }
                RETURN({}, err);
            }
            /* fallthrough */
        default:
            VRelease(map);
            RETURN({}, mkUnexpectedError(
                r, S("use ',' to list more items or close it with '}'")
            ));
        }
    }
}

static T2(Value, Error) parseJSON(Zone *z, Reader r) {
    eatSpaces(r);
    Error err = {};

    char c = ReaderPeekChar(r, &err);
    switch (c) {
    case '0' ... '9':
    case '.':
    case '-':
        return parseNum(r);
    case 't': case 'f': case 'n':
        return parseWord(r);
    case '"':
        return parseStr(z, r);
    case '{':
        return parseMap(z, r);
    case '[':
        return parseList(z, r);

    case 0:
        if (err.tab) {
            RETURN({}, err);
        }
        /* fallthrough */
    default:
        RETURN({}, mkUnexpectedError(r, S("")));
    }
}

T2(Value, Error) FastUnJSON(Zone *z, Reader r) {
    return parseJSON(z, r);
}
