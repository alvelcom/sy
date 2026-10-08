// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/arena.h"

#include "vm/alloc.h"
#include "vm/stream.h"

typedef struct {
    Zone *zone;

    Stored *cur;
    i16     pos; // offset in bytes inside cur->a
    i16     cap; // in bytes
    bool    onceRefered;
} StrBuilder;

typedef struct {
    Value type;
    Zone *zone;
    i32   width;
    
    Stored *cur;
    i32     pos;   // index in cur->a[]
    i32     field; // current field number [0 .. VLen(type))
    i32     highestRef;

    StrBuilder strBuilder;

    Sink *sink;
} TableBuilder;

void SBReset(StrBuilder *sb);

static inline Value SBMkStrSlow(StrBuilder *sb, Str s) {
    if (unlikely(s.len > sb->cap - sb->pos)) {
        SBReset(sb);

        sb->cur = ZAllocNoZero(sb->zone, VStr, PAGE_SIZE/ValueSize - 1);
        sb->cap = sb->cur->size * ValueSize;

        assert(s.len < sb->cap - sb->pos);
    }

    memcpy((char *)sb->cur->a + sb->pos, s.a, s.len);
    Value out = {.str={
        .ptr   = PackTightPtr(1, VTStr, sb->cur),
        .begin = sb->pos,
        .end   = sb->pos + s.len,
    }};
    sb->pos += s.len;

    if (!sb->onceRefered) {
        out.borrow = false;
        sb->onceRefered = true;
    }
    return out;
}

static never_inline Value SBMkStr(StrBuilder *sb, Str s) {
    if (s.len == 0) {
        return MkEmptyStr;
    }
    if (likely(s.len <= IStrMaxLen)) {
        return MkStr(NULL, s);
    }
    if (unlikely(s.len > 128 - ValueSize)) {
        return MkStrCold(sb->zone, s);
    }

    return SBMkStrSlow(sb, s);
}

void TBInit(TableBuilder *tb, Zone *z, Value type, Sink *out);
Error TBFlush(TableBuilder *tb);
Error TBRow(TableBuilder *tb);

static always_inline void TBAppend(TableBuilder *tb, CONSUME Value v) {
    if (unlikely(tb->field >= tb->width)) {
        VRelease(v);
        return;
    }

    tb->cur->a[tb->pos].v = v;
    tb->pos++;
    tb->field++;

    if (v.tag >= VTRef) {
        tb->highestRef = tb->pos;
    }
}

static always_inline void TBAppendStr(TableBuilder *tb, Str s) {
    TBAppend(tb, SBMkStr(&tb->strBuilder, s));
}
