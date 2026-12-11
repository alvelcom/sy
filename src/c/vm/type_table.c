// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/defer.h"

#include "vm/alloc.h"
#include "vm/value.h"

/*
 * Tables, Rows and Records
 */

Value MkRecordType(Zone *z, CONSUME Values fields) {
    isize extraStrs = 0;
    for (i32 i = 0; i < fields.len; i++) {
        switch (fields.a[i].tag) {
        case VTIStr:
            continue;
        case VTStr: {
            isize len = VStrRef(&fields.a[i]).len;
            if (len > IStrMaxLen) {
                extraStrs += len;
            }
            continue;
        }
        default:
            NOT_IMPLEMENTED();
        }
    }

    assert(fields.len < INT16_MAX);

    u32 size = fields.len + (extraStrs + ValueSize - 1) / ValueSize;
    Stored *s = ZAlloc(z, VRecordType, size);

    char *base = (void *)&s->a[fields.len];
    char *pos = base;
    for (i32 i = 0; i < fields.len; i++) {
        Value f = fields.a[i];
        switch (f.tag) {
        default:
            abort();
        case VTIStr:
            s->a[i].v = f;
            break;
        case VTStr: {
            if (!s->refsBegin) {
                s->refsBegin = i;
            }
            s->refsEnd = i;

            Str str = VStrRef(&f);
            if (str.len > IStrMaxLen) {
                s->a[i].v = MkStr(NULL, str);
            } else {
                memcpy(pos, str.a, str.len); 
                s->a[i].v = (Value){.str = {
                    .ptr = PackTightPtr(1, VTStr, s),
                    .begin = pos - base,
                    .end = pos - base + str.len,
                }};
                pos += str.len;
            }
            break;
        }
        }
    }

    s->refsEnd = fields.len;

    return (Value){.ref = {
        .hdr = VTNormalHdr(VRecordType),
        .data = fields.len,
        .ptr = s,
    }};
}

isize vRecordTypeLen(Value v) {
    return v.ref.data;
}

T2(StoredPtr, charPtr) MkTableStored(Zone *z, CONSUME Value type, u32 cap) {
    assert(VType(type) == VRecordType);

    Stored *s = ZAllocNoZero(z, VTable, cap);
    s->refsEnd = 1;
    s->a[0].v = VUnBorrow(type);

    return (T2(StoredPtr, charPtr)){s, (void *)&s->a[s->size - 1]};
}

Value MkTable(Stored *s, i32 pos) {
    i32 width = VLen(s->a[0].v);
    return (Value){.table = {
        .ptr = PackTightPtr(0, VTTable, s),
        .width = width,
        .begin = 0,
        .end = (pos - 1) / width,
    }};
}

isize vTableLen(Value v) {
    return v.table.end - v.table.begin;
}

Value vTableIndex(CONSUME Value t, Value index) {
    VTRY(EXPECT_VTYPE(index, VInt));
    isize idx = ISIZE(index._int.i);

    assert(t.tag == VTTable);
    ValueTable table = t.table;

    i32 width = table.width;
    i32 len = (isize)table.end - (isize)table.begin;
    if (unlikely(idx >= len || (idx < 0 && -idx > len))) {
        return PackIface(Errorf(
            "bound", "bad index %ld for a table of length %ld", idx, len
        ));
    }
    if (idx < 0) {
        idx = len - idx;
    }
    idx += table.begin;

    assert(width < (1<<12)); // TODO
    assert(idx   < (1<<20)); // TODO
    Value out = {.ref = {
        .hdr = VTNormalHdr(VRow),
        .data = width << 20 | (u32)idx,
        .ptr = UnpackTightPtr(table.ptr),
    }};
    out.borrow = t.borrow;
    return out;
}

Value vTableIndexTake(Value t, isize idx) {
    Value v = vTableIndex(VBorrow(t), MkInt(idx));
    if (IS(v, Error)) {
        return v;
    }
    return VUnBorrow(v);
}

Value vTableSlice(CONSUME Value ref, Value vbegin, Value vend) {
    VTRY(EXPECT_VTYPE(vbegin, VInt));
    VTRY(EXPECT_VTYPE(vend, VInt));
    i64 begin = vbegin._int.i, end = vend._int.i;

    assert(ref.tag == VTTable);
    assert(begin <= ref.table.end - ref.table.begin);
    assert(end   <= ref.table.end - ref.table.begin);
    assert(begin <= end);

    Value sub = ref;
    sub.table.begin = ref.table.begin + begin;
    sub.table.end   = ref.table.begin + end;
    return sub;
}

Error vTableIterate(Value CONSUME ref, ValueIterator it) {
    Stored *ptr = UnpackTightPtr(ref.table.ptr);
    if (!ptr) {
        assert(ref.table.end == ref.table.begin);
        return NoError;
    }

    defer { VRelease(ref); };

    Value borrowed = VBorrow(ref);
    for (i32 i = ref.table.begin; i < ref.table.end; i++) {
        Error err = ICALL(it, Iterate, vTableIndex(borrowed, MkInt(i)));
        if (err.tab) {
            return ErrSkip(err, ErrStop);
        }
    }
    return NoError;
}

isize vRowLen(Value v) {
    return (u32)v.ref.data >> 20;
}

Value vRowIndexInt(CONSUME Value v, isize idx) {
    assert(VType(v) == VRow);

    i32 width = (u32)v.ref.data >> 20;
    if (unlikely(idx >= width)) {
        VRelease(v);
        return PackIface(Errorf(
            "bound", "bad index %ld for a row of length %d", idx, width
        ));
    }

    i32 rowIdx = (u32)v.ref.data & 0x000F'FFFF;
    i32 pos = 1 + width*rowIdx + idx;
    Value out = v.ref.ptr->a[pos].v;
    if (v.borrow) {
        out.borrow = true;
        return out;
    } else if (VStored(out) != v.ref.ptr) {
        VRelease(v);
    }
    return out;
}

Value vRowIndex(CONSUME Value v, Value key) {
    assert(VType(v) == VRow);

    Value typ = MBorrow(&VStored(v)->a[0]);
    i32 len = typ.ref.data;

    for (i32 i = 0; i < len; i++) {
        if (VEqual(VStored(typ)->a[i].v, key)) {
            return vRowIndexInt(v, i);
        }
    }

    return PackIface(ErrKeyNotFound);
}


typedef union {
    KVIteratorSpace space;
    struct {
        Value row;
        i32   pos;
    };
} rowIterator;

static bool rowItHasMore(void *self) {
    rowIterator *it = self;
    i32 width = (u32)it->row.ref.data >> 20;
    return it->pos < width;
}

static Value2 rowItNext(void *self) {
    rowIterator *it = self;
    u32 data = (u32)it->row.ref.data;
    i32 width = data >> 20;
    i32 rowIdx = data & 0x000F'FFFF;

    assert(it->pos < width);

    Value typ = it->row.ref.ptr->a[0].v;
    assert(VType(typ) == VRecordType);

    Value (*access)(MemValue *) = VReadOnly(it->row) ? MBorrow : MTake;
    i32 pos = it->pos;
    i32 index = 1 + width*rowIdx + it->pos;
    it->pos++;
    return (Value2){
        MBorrow(&typ.ref.ptr->a[pos]),
        access(&it->row.ref.ptr->a[index]),
    };
}

static void rowItFree(void *self) {
    rowIterator *it = self;
    VRelease(it->row);
}

IMPLEMENT_PROTO(KVIterator, rowKVIterator, rowIterator);
IMPLEMENT_CUSTOM(KVIterator, rowKVIterator, rowIterator)
    .HasMore = rowItHasMore,
    .Next = rowItNext,
    .Free = rowItFree,
END_IMPLEMENT

KVIterator vRowMkKVIterator(Value CONSUME row, KVIteratorSpace *space) {
    rowIterator *it = (void *)space;
    it->row = row;
    it->pos = 0;
    return MkIface(rowKVIterator, it);
}
