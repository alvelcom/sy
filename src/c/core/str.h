// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/arena.h"

rune  StrNextRune(Str sb, isize *pos);
bool  StrEqual(Str a, Str b);
i8    StrCompare(Str a, Str b); // a < b => -1, a == b => 0, a > b => +1
bool  StrCEqual(Str a, const char *b);
bool  StrHasPrefix(Str s, Str prefix);
bool  StrHasSuffix(Str s, Str suffix);
Str   StrCommonPrefix(Str a, Str b);
Str   StrTrimSpaces(Str s);
Str   StrTrimSpacesLeft(Str s);
Str   StrTrimSpacesRight(Str s);
char *StrCStr(Str in, char *out, size_t outSize);
isize StrIndexByte(Str in, u8 x);
isize StrIndexByte2(Str in, u8 x1, u8 x2);
isize StrIndexByte3(Str in, u8 x1, u8 x2, u8 x3);
isize StrIndexAny(Str in, Str chars);
isize StrIndex(Str in, Str needle);
isize StrLastIndexByte(Str in, u8 x);

Str  StrJoin(Arena *a, Strs list, Str join);
Strs StrSplitByte(Arena *a, Str s, u8 sep);

Str StrInplaceCut(Str s, isize maxLen);

// StrsHasPrefix accepts sorted slice of strings and returns a subslice
// where each strings has the given prefix. 
Strs StrsWithPrefix(Strs strs, Str prefix);

i32 StrsIndex(Strs in, Str needle);

Str StrAppend(Arena *arena, Str a, Str b);

isize StrMove(Str dest, Str src);
Str   StrCopy(Arena *a, Str s);
ZStr  StrCopyNull(Arena *a, Str s);
Str   StrCCopy(Arena *a, const char *in);
char *CStrCopy(Arena *a, Str s);
Str StrReplaceIndex(Arena *a, Str src, isize begin, isize end, Str replace);

static always_inline Str StrSlice(Str s, isize begin, isize end) {
    return SUBSLICE(s, begin, end);
}

static always_inline Bytes StrToBytes(Str s) {
    return (Bytes){ (char *)s.a, s.len, 0 };
}

static always_inline Str BytesToStr(Bytes b) {
    // TODO: check UTF-8 is valid
    return (Str){ b.a, b.len };
}

#define InplaceStr(s) ((Str){.a = s, .len = strlen(s)})

#define CStr(s, buf) StrCStr(s, buf, sizeof(buf))
#define EmptyStr ((Str){0})


#define ZBYTES_APPEND_ZERO(buf) do { APPEND(buf, '\0'); (buf).len--; }
