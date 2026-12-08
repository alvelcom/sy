// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov


#include <ctype.h>
#include <string.h>
#include <stdio.h>

#include "core/bytes.h"
#include "core/simd.h"
#include "core/str.h"
#include "core/strbuf.h"

rune StrNextRune(Str sb, isize *pos) {
    assert(sb.a != 0);
    isize tmp = 0;
    if (pos == 0)       { pos = &tmp; }
    if (*pos >= sb.len) { return 0;   }

    u8 *base = (u8 *)sb.a + *pos;

    rune c = *base;
    if (c < 128) { // 1 byte
        *pos += 1;
        return c;
    }

#   define test(offset) ((base[offset] & 0xC0) == 0x80)
#   define take(offset) (rune)(base[offset] & 0x3F)

    if ((c & 0xE0) == 0xC0) { // 2 bytes
        if (*pos + 2 <= sb.len && test(1)) {
            rune out = (c & 0x1F) << 6 | take(1);
            *pos += 2;
            return out;
        }
    } else if ((c & 0xF0) == 0xE0) { // 3 bytes
        if (*pos + 3 <= sb.len && test(1) && test(2)) {
            rune out = (c & 0x0F) << 12 | take(1) << 6 | take(2);
            *pos += 3;
            return out;
        }
    } else if ((c & 0xF8) == 0xF0) { // 4 bytes
        if (*pos + 4 <= sb.len && test(1) && test(2) && test(3)) {
            rune out = (c & 0x7) << 18 | take(1) << 12 | take(2) << 6 | take(3);
            *pos += 4;
            return out;
        }
    }

#   undef test
#   undef take

    Str x = SLICE_TRUNCATE(SUBSLICE(sb, *pos, sb.len), 30);
    Printf("x = %q, pos = %zd\n", sb, *pos);
    PANICF("bad bytes: %q", x);
}

bool StrEqual(Str a, Str b) {
    if (a.len != b.len) return false;
    if (a.len == 0) return true;
    if (a.a == b.a) return true;

    return memcmp(a.a, b.a, a.len) == 0;
}

i8 StrCompare(Str a, Str b) {
    isize len = MIN(a.len, b.len);
    if (len) {
        assume(len < SIZE_MAX);
        i32 res = memcmp(a.a, b.a, len);
        if (res) {
            return CLAMP(res, -1, +1);
        }
    }
    if (a.len == b.len) {
        return 0;
    }
    return a.len < b.len ? -1 : +1;
}

bool StrCEqual(Str a, const char *b) {
    for (i32 i = 0; i < a.len; i++) {
        if (b[i] == 0 || a.a[i] != b[i]) {
            return false;
        }
    }
    return b[a.len] == 0;
}

bool StrHasPrefix(Str s, Str prefix) {
    if (prefix.len == 0) {
        return true;
    }
    if (prefix.len > s.len) {
        return false;
    }

    return memcmp(s.a, prefix.a, prefix.len) == 0;
}

bool StrHasSuffix(Str s, Str suffix) {
    if (suffix.len == 0) {
        return true;
    }
    if (suffix.len > s.len) {
        return false;
    }

    return memcmp(s.a + s.len - suffix.len, suffix.a, suffix.len) == 0;
}

Str StrCommonPrefix(Str a, Str b) {
    isize i = 0;
    for (; i < MIN(a.len, b.len); i++) {
        if (a.a[i] != b.a[i]) {
            break;
        }
    }
    return (Str){ a.a, i };
}

Str StrTrimSpacesLeft(Str s) {
    for ( ; s.len > 0 && isspace(*s.a); s.a++, s.len--);
    return s;
}
Str StrTrimSpacesRight(Str s) {
    for ( ; s.len > 0 && isspace(s.a[s.len-1]); s.len--);
    return s;
}

Str StrTrimSpaces(Str s) {
    assert(s.len == 0 || s.a != 0);
    for ( ; s.len > 0 && isspace(*s.a); s.a++, s.len--);
    for ( ; s.len > 0 && isspace(s.a[s.len-1]); s.len--);
    return s;
}

char *StrCStr(Str in, char *out, size_t outSize) {
    assert(in.len < outSize);
    memcpy(out, in.a, in.len);
    out[in.len] = '\0';
    return out;
}

static always_inline u8x16 eq1(void *restrict self, u8x16 in) {
    u8x16 *params = self;
    return u8x16Equal(in, *params);
}

isize StrIndexByte(Str in, u8 x1) {
    u8x16 xx = u8x16Init(x1);
    return BytesIndexFunc(StrToBytes(in), eq1, &xx);
}

static always_inline u8x16 eq2(void *restrict self, u8x16 in) {
    u8x16 *params = self;
    return u8x16Or(
        u8x16Equal(in, params[0]),
        u8x16Equal(in, params[1])
    );
}

isize StrIndexByte2(Str in, u8 x1, u8 x2) {
    u8x16 xx[2] = {
        u8x16Init(x1),
        u8x16Init(x2),
    };

    return BytesIndexFunc(StrToBytes(in), eq2, xx);
}

static always_inline u8x16 eq3(void *restrict self, u8x16 in) {
    u8x16 *params = self;
    return u8x16Or(
        u8x16Or(
            u8x16Equal(in, params[0]),
            u8x16Equal(in, params[1])
        ),
        u8x16Equal(in, params[2])
    );
}

isize StrIndexByte3(Str in, u8 x1, u8 x2, u8 x3) {
    u8x16 xx[3] = {
        u8x16Init(x1),
        u8x16Init(x2),
        u8x16Init(x3)
    };

    return BytesIndexFunc(StrToBytes(in), eq3, xx);
}

isize StrIndexAny(Str in, Str chars) {
    for (isize i = 0; i < in.len; i++) {
        if (StrIndexByte(chars, in.a[i]) >= 0) {
            return i;
        }
    }
    return -1;
}

isize StrIndex(Str in, Str needle) {
    char *offset = memmem(in.a, in.len, needle.a, needle.len);
    return offset ? offset - in.a : -1;
}

isize StrLastIndexByte(Str in, u8 x1) {
    if (!in.len) {
        return -1;
    }

    u8x16 xx1 = u8x16Init(x1);
    const intptr_t chunk = sizeof(u8x16);

    const char *it = in.a + in.len - 1;
    for (; it >= in.a + chunk; it -= chunk) {
        u8x16 data = u8x16LoadU(it - chunk + 1);
        u16 mask = u8x16EqualMask(xx1, data);
        if (mask) {
            u16 pos = __builtin_clzll((u64)mask) + 16 - 64;
            return (intptr_t)(it - in.a) - pos;
        }
    }

    for (; it >= in.a; it--) {
        if (*it == x1) {
            return (intptr_t)(it - in.a);
        }
    }
    return -1;
}


Strs StrSplitByte(Arena *a, Str s, u8 sep) {
    Strs out = {};
    for (;;) {
        isize i = StrIndexByte(s, sep);
        if (i == -1) {
            APPEND_ARENA(a, out, s);
            return out;
        }

        APPEND_ARENA(a, out, (Str){s.a, i});
        s.a   += i + 1;
        s.len -= i + 1;
    }
}

Str StrJoin(Arena *a, Strs list, Str join) {
    isize len = (list.len - 1) * join.len;
    for (i32 i = 0; i < list.len; i++) {
        len += list.a[i].len;
    }

    assert(len < INT32_MAX);
    StrBuf out = {ArenaAlloc(a, 1, len), 0, len};
    for (i32 i = 0; i < list.len; i++) {
        if (i) {
            out = StrBufAppend(out, join);
        }
        out = StrBufAppend(out, list.a[i]);
    }
    return StrBufToStr(out);
}

Strs StrsWithPrefix(Strs strs, Str prefix) {
    i32 l = -1, r = strs.len;
    while (l + 1 < r) {
        i32 m = l + (r - l) / 2;
        i32 cmp = StrCompare(strs.a[m], prefix);
        if (cmp == 0) {
            r = m;
            break;
        } else if (cmp > 0) {
            r = m;
        } else {
            l = m;
        }
    }
    i32 begin = r;
    if (begin >= strs.len || !StrHasPrefix(strs.a[begin], prefix)) {
        return (Strs){};
    }

    l = begin, r = strs.len;
    while (l + 1 < r) {
        i32 m = l + (r - l) / 2;
        if (StrHasPrefix(strs.a[m], prefix)) {
            l = m;
        } else {
            r = m;
        }
    }
    i32 end = r;
    return SUBSLICE(strs, begin, end);
}

i32 StrsIndex(Strs in, Str needle) {
    for (i32 i = 0; i < in.len; i++) {
        if (StrEqual(in.a[i], needle)) {
            return i;
        }
    }
    return -1;
}

Str StrAppend(Arena *arena, Str a, Str b) {
    if (a.len == 0 && b.len == 0) {
        return (Str){};
    }

    char *out = ArenaAlloc(arena, 1, a.len + b.len);
    if (a.len) memcpy(out,         a.a, a.len);
    if (b.len) memcpy(out + a.len, b.a, b.len);
    return (Str){
        .a = out,
        .len = a.len + b.len,
    };
}

Str StrInplaceCut(Str s, isize maxLen) {
    assert(maxLen > 3);
    if (s.len > maxLen) {
        s = SUBSLICE(s, 0, maxLen);
        char *ptr = (char *)s.a;
        ptr[maxLen - 1] = '.';
        ptr[maxLen - 2] = '.';
        ptr[maxLen - 3] = '.';
    }
    return s;
}

isize StrMove(Str dest, Str src) {
    isize len = MIN(dest.len, src.len);
    if (len > 0) {
        memcpy((char *)dest.a, src.a, len);
    }
    return len;
}

Str StrCopy(Arena *a, Str in) {
    if (in.len == 0) {
        return EmptyStr;
    }
    char *out = ArenaAlloc(a, 1, in.len);
    memcpy(out, in.a, in.len);
    return (Str){
        .a = out,
        .len = in.len,
    };
}

Str StrCopyNull(Arena *a, Str s) {
    char *cstr = CStrCopy(a, s);
    return (Str){ cstr, s.len };
}

Str StrCCopy(Arena *a, const char *in) {
    if (in == NULL || *in == '\0') {
        return EmptyStr;
    }

    isize len = strlen(in);
    char *out = ArenaAlloc(a, 1, len);
    memcpy(out, in, len);
    return (Str){
        .a = out,
        .len = len,
    };
}

char *CStrCopy(Arena *a, Str s) {
    char *out = ArenaAlloc(a, 1, s.len + 1);
    memcpy(out, s.a, s.len);
    out[s.len] = 0;
    return out;
}

Str StrReplaceIndex(Arena *a, Str src, isize begin, isize end, Str replace) {
    isize len = src.len + replace.len - (end - begin);
    Bytes out = ARENA_MAKE_SLICE(a, Bytes, 0, len);
    BytesWrite(&out, StrToBytes(SUBSLICE(src, 0, begin)));
    BytesWrite(&out, StrToBytes(replace));
    BytesWrite(&out, StrToBytes(SUBSLICE(src, end, src.len)));
    return BytesToStr(out);
}
