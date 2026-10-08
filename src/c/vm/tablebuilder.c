// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "vm/tablebuilder.h"

void SBReset(StrBuilder *sb) {
    if (!sb->onceRefered && sb->cur) {
        ZFree(sb->cur);
    }
    sb->cur = NULL;
    sb->pos = 0;
    sb->cap = 0;
    sb->onceRefered = false;
}

static Error flush(TableBuilder *tb, bool create) {
    SBReset(&tb->strBuilder);

    TableBuilder old = *tb;
    if (create) {
        T2(StoredPtr, charPtr) ret = MkTableStored(
            tb->zone, VReference(tb->type),
            2*1024*1024/ValueSize - 1       // 2MB to fit nicely in huge pages
        );
        tb->cur   = ret._1;
        tb->pos   = 1;
        tb->field = 0;
        tb->highestRef = tb->pos;
    }
    if (!old.cur) {
        return NoError;
    }

    if (old.field != 0) {
        while (old.field < old.width) {
            TBAppend(&old, MkNull);
        }
        old.field = 0;
    }
    old.cur->refsEnd = old.highestRef;
    return SinkPutBatch(old.sink, MkTable(old.cur, old.pos));
}

void TBInit(TableBuilder *tb, Zone *z, Value type, Sink *out) {
    *tb = (TableBuilder){
        .zone = z,
        .type = type,
        .width = VLen(type),
        .sink = out,
        .strBuilder = {
            .zone = z
        },
    };
    flush(tb, true);
}

Error TBFlush(TableBuilder *tb) {
    return flush(tb, false);
}

Error TBRow(TableBuilder *tb) {
    while (tb->field < tb->width) {
        TBAppend(tb, MkNull);
    }
    tb->field = 0;

    // ensure we have a space for the next row
    if (tb->pos + tb->width > tb->cur->size) {
        return ErrSkip(flush(tb, true), ErrEnough);
    }
    return NoError;
}
