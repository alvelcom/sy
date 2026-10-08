// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/arena.h"
#include "core/io.h"
#include "core/str.h"

typedef struct {
    char *a;
    i32 len;
    i32 cap;
} StrBuf;

typedef struct StrBufChainElement {
    struct StrBufChainElement *next;
    i32 len;
    i32 cap;
    char a[];
} StrBufChainElement;

typedef struct {
    Bytes _;

    Arena *arena;
    StrBufChainElement *head, *tail;
    isize len;
} StrBufChain;

StrBuf StrBufGrow(StrBuf sb, i32 newSize);
StrBuf StrBufAppend(StrBuf sb, Str s);
StrBuf StrBufAppendArena(Arena *a, StrBuf sb, Str s);

i32 StrBufWrite(StrBuf *sb, Str s);                                      

Str   StrBufChainToStr (Arena *a, StrBufChain *chain);
char *StrBufChainToCStr(Arena *a, StrBufChain *chain);
                                      
#define StrBufLocal(n) ((StrBuf){.a = (char[n]){}, .len = 0, .cap = (n)})
#define StrBufToStr(sb) ({              \
    StrBuf _sb = (sb);                  \
    (Str){ _sb.a, _sb.len };            \
})

#define StrBufToBytes(sb) ({            \
    StrBuf _sb = (sb);                  \
    (Bytes){ _sb.a, _sb.len, _sb.cap }; \
})
     
extern const TypeInfo StrBufTI;
extern const TypeInfo StrBufChainElementTI;
extern const TypeInfo StrBufChainTI;
IMPLEMENT_PROTO(Writer, StrBufChainWriter,  StrBufChain);
IMPLEMENT_PROTO(Writer, BytesWriter,      Bytes);
IMPLEMENT_PROTO(Writer, FixedBytesWriter, Bytes);

typedef struct {
    Bytes  buf;
    Arena *arena;
} ArenaBytes;
IMPLEMENT_PROTO(Writer, ArenaBytesWriter, ArenaBytes);

