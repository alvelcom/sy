// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/defer.h"
#include "core/hash.h"

#include "vm/alloc.h"
#include "vm/value.h"

/*
 * Generic functions for list-like types
 */

struct genericFormatter {
    Writer w;
    struct Format fmt;
    bool first;
};

static Error listItemToJSON(void *self, Value CONSUME v) {
    defer { VRelease(v); }

    struct genericFormatter *state = self;

    if (state->first) {
        state->first = false;
    } else {
        TRY(FPutLit(", ", state->w));
    }

    return VTypeTab(v)->ToJSON(v, state->w);
}

static Error listItemFormat(void *self, Value CONSUME v) {
    defer { VRelease(v); }

    struct genericFormatter *state = self;

    if (state->first) {
        state->first = false;
    } else {
        TRY(FPutLit(", ", state->w));
    }

    return VTypeTab(v)->Format(v, state->fmt, state->w);
}

Error vGenericListToJSON(Value in, Writer w) {
    struct genericFormatter state = {
        .w = w,
        .first = true,
    };

    return UNTIL_ERROR(
        FPutLit("[", w),
        VIterate(VBorrow(in), MkFunc(ValueIterator, listItemToJSON, &state)),
        FPutLit("]", w)
    );
}

Error vGenericListFormat(Value in, struct Format fmt, Writer w) {
    struct genericFormatter state = {
        .w = w,
        .fmt = fmt,
        .first = true,
    };

    return UNTIL_ERROR(
        FPutLit("[", w),
        VIterate(VBorrow(in), MkFunc(ValueIterator, listItemFormat, &state)),
        FPutLit("]", w)
    );
}

static Error listItemPretty(void *self, Value CONSUME v) {
    defer { VRelease(v); }

    RichList  list  = *(RichList *)self;
    RichBlock block = { list.tab->RichBlock, list.self };

    TRY(ICALL(list, Item, (Style){}));
    return VTypeTab(v)->Pretty(v, block);
}

Error vGenericListPretty(Value in, RichBlock b) {
    RichList list = ICALL(b, List, LIST_STYLE);
    Error err = VTypeTab(in)->Iterate(
        VBorrow(in), MkFunc(ValueIterator, listItemPretty, &list)
    );
    return ErrJoin(err, ICALL(b, EndList, list));
}

bool vListEqual(Value a, Value b) {
    if (VLen(a) != VLen(b)) {
        return false;
    }

    Stored *sa = UnpackTightPtr(a.list.ptr);
    Stored *sb = UnpackTightPtr(b.list.ptr);

    isize len = VLen(a);
    for (isize idx = 0; idx < len; idx++) {
        isize i = a.list.begin + idx;
        isize j = b.list.begin + idx;
        if (!VEqual(sa->a[i].v, sb->a[j].v)) {
            return false;
        }
    }
    return true;
}

u128 vListHash(Value in, u128 chain) {
    assume(in.tag == VTList);
    Stored *s = UnpackTightPtr(in.list.ptr);

    for (i32 i = in.list.begin; i < in.list.end; i++) {
        Value v = s->a[i].v;
        chain = VTypeTab(v)->Hash(v, chain);
    }
    return Hash64(in.list.end - in.list.begin, chain);
}

Error vListToJSON(Value in, Writer w) {
    assume(in.tag == VTList);
    Stored *s = UnpackTightPtr(in.list.ptr);

    TRY(FPutLit("[", w));
    for (i32 i = in.list.begin; i < in.list.end; i++) {
        Value v = s->a[i].v;
        TRY(VTypeTab(v)->ToJSON(v, w)); 
        if (i+1 < in.list.end) {
            TRY(FPutLit(", ", w));
        }
    }
    return FPutLit("]", w);
}

Error vListFormat(Value in, struct Format fmt, Writer w) {
    assume(in.tag == VTList);
    Stored *s = UnpackTightPtr(in.list.ptr);

    TRY(FPutLit("[", w));
    for (i32 i = in.list.begin; i < in.list.end; i++) {
        Value v = s->a[i].v;
        TRY(VTypeTab(v)->Format(v, fmt, w)); 
        if (i+1 < in.list.end) {
            TRY(FPutLit(", ", w));
        }
    }
    return FPutLit("]", w);
}

Error vListPretty(Value in, RichBlock b) {
    Stored *s = UnpackTightPtr(in.list.ptr);
    i32 len = in.list.end - in.list.begin;
    if (len == 0) {
        return RichPrint(b, S("[]"));
    } else if (len == 1) {
        Value v = s->a[in.list.begin].v;
        return UNTIL_ERROR(
            RichPrint(b, S("[")),
            VTypeTab(v)->Pretty(v, b),
            RichPrint(b, NO_STYLE, S("]"))
        );
    }

    RichList  list  = ICALL(b, List, LIST_STYLE);
    RichBlock inner = { list.tab->RichBlock, list.self };

    Error err = {};
    for (i32 i = in.list.begin; i < in.list.end; i++) {
        Value v = s->a[i].v;

        err = ICALL(list, Item, (Style){});
        if (err.tab) {
            break;
        }

        err = VTypeTab(v)->Pretty(v, inner);
        if (err.tab) {
            break;
        }
    }

    return ErrJoin(err, ICALL(b, EndList, list));
}

Value vListIn(Value in, Value el) {
    Stored *s = VStored(in);
    for (isize i = in.list.begin; i < in.list.end; i++) {
        if (VEqual(s->a[i].v, el)) {
            return MkBool(true);
        }
    }
    return MkBool(false);
}


// MkList allocates an array and returns a list pointing to it
Value MkList(Zone *z, i32 len, i32 cap) {
    if (cap == 0) {
        cap = len;
    }
    assert(len <= cap);
    if (cap == 0) {
        return (Value){ .list = {
            .ptr = PackTightPtr(0, VTList, NULL),
            .begin = 0,
            .end = 0
        }};
    }

    Stored *s = ZAlloc(z, VList, cap);
    s->refsEnd = len;

    return (Value){.list = {
        .ptr   = PackTightPtr(0, VTList, s),
        .begin = 0,
        .end   = len,
    }};
}

// MkListFromValues creates stored array inplace by replacing in[0] with
// stored header
Value MkListFromValues(Values in) {
    assert(in.len <= in.cap);
    assert((in.cap & 1) == 0);

    Stored *arr = (void *)in.a;
    *arr = (Stored){
        .refCounter = 1,
        .size = in.cap - 1,
        .refsEnd = in.len - 1,
    };
    return (Value){.list={
        .ptr   = PackTightPtr(0, VTList, arr),
        .begin = 0,
        .end   = in.len - 1,
    }};
}

isize VListLen(Value s) {
    return s.list.end - s.list.begin;
}


i8 vGenericListCompare(Value a, Value b) {
    a = VBorrow(a);
    b = VBorrow(b);

    isize la = VLen(a);
    isize lb = VLen(b);
    for (isize i = 0; i < MIN(la, lb); i++) {
        i8 cmp = VCompare(VIndexInt(a, i), VIndexInt(b, i));
        if (cmp != 0) {
            return cmp;
        }
    }
    return CLAMP(la - lb, (isize)-1, (isize)+1);
}

Value vGenericListCmp(Zone *z, Value a, Value b) {
    defer { VRelease(a); VRelease(b); }
    return MkInt(vGenericListCompare(a, b));
}

Value vGenericListEq(Zone *z, Value a, Value b) {
    return MkBool(vGenericListCompare(a, b) == 0);
}

Value ListCopy(Zone *z, Value in, u32 cap) {
    Stored *old = UnpackTightPtr(in.list.ptr);
    isize len = in.list.end - in.list.begin;
    Value out = MkList(z, len, cap);
    Stored *new = UnpackTightPtr(out.list.ptr);
    MCopyAll(
        SFull(new),
        SUBSLICE(SFull(old), in.list.begin, in.list.end)
    );
    return out;
}

Value vListIndexTake(Value ref, isize idx) {
    Stored *s = UnpackTightPtr(ref.list.ptr);

    i64 len = ref.list.end - ref.list.begin;
    if (unlikely(idx >= len || (idx < 0 && -idx > len))) {
        return PackIface(Errorf(
            "bound", "bad index %zd for a list of length %zd", idx, len
        ));
    }
    if (idx < 0) {
        idx = len + idx;
    }

    MemValue *mem = &s->a[ref.list.begin + idx];
    return (VReadOnly(ref) ? MBorrow : MTake)(mem);
}

Value vListIndex(CONSUME Value ref, Value idx) {
    defer { VRelease(ref); }
    VTRY(EXPECT_VTYPE(idx, VInt));

    return vListIndexTake(ref, ISIZE(idx._int.i));
}

MemValuePtr vListIndexUpdate(Zone *z, MemValue *mem, Value CONSUME index, Error *err) {
    *err = EXPECT_VTYPE(index, VInt);
    if (err->tab) {
        VRelease(index);
        return NULL;
    }
    i64 idx = index._int.i;

    Value ref = mem->v;
    assume(ref.tag == VTList);
    
    i64 len = ref.list.end - ref.list.begin;
    if (unlikely(idx < 0)) {
        if (idx < -len) {
            *err = Errorf(
                "bound", "bad index %ld for a list of length %ld", idx, len
            );
            return NULL;
        }
        idx = len + idx;
    }
    if (unlikely(idx >= len)) {
        *err = Errorf(
            "bound", "index %zd is bigger than a length %zd", idx, len
        );
        return NULL;
    }
    
    if (VReadOnly(ref)) {
        MSet(mem, ListCopy(z, ref, 0));
        ref = mem->v;
    }
    
    Stored *s = UnpackTightPtr(ref.list.ptr);
    return &s->a[ref.list.begin + idx];
}

Value vListSlice(CONSUME Value ref, Value vbegin, Value vend) {
    if (VType(vbegin) == VNull) {
        vbegin = MkInt(0);
    }
    if (VType(vend) == VNull) {
        vend = MkInt(VLen(ref));
    }
    Error err = UNTIL_ERROR(
        EXPECT_VTYPE(vbegin, VInt),
        EXPECT_VTYPE(vend, VInt)
    );
    if (err.tab) {
        VRelease(ref);
        return PackIface(err);
    }
    i64 begin = vbegin._int.i, end = vend._int.i;
    i64 len = ref.list.end - ref.list.begin;
    if (unlikely(begin > len || end > len || begin < -len - 1 || end < -len - 1)) {
        VRelease(ref);
        return PackIface(Errorf(
            "bound", "[%zd .. %zd]: index is out of bound (length is %zd)", begin, end, len
        ));
    }
    if (begin < 0) {
        begin += len;
    }
    if (end < 0) {
        end += len;
    }
    assert(begin >= 0 && end >= 0);
    if (unlikely(end < begin)) {
        VRelease(ref);
        return PackIface(Errorf(
            "bound", "[%zd .. %zd]: end is lower than begin", begin, end
        ));
    }

    Value sub = ref;
    sub.list.begin = ref.list.begin + begin;
    sub.list.end   = ref.list.begin + end;
    return sub;
}

Value vListSliceSet(
    Zone *z, Value CONSUME ref, Value vbegin, Value vend, Value CONSUME newList
) {
    if (VType(vbegin) == VNull) {
        vbegin = MkInt(0);
    }
    if (VType(vend) == VNull) {
        vend = MkInt(VLen(ref));
    }
    Error err = UNTIL_ERROR(
        EXPECT_VTYPE(vbegin, VInt),
        EXPECT_VTYPE(vend, VInt)
    );
    if (err.tab) {
        VRelease(ref);
        VRelease(newList);
        return PackIface(err);
    }
    if (!VTabHasIndexTake(VTypeTab(newList))) {
        VRelease(ref);
        VRelease(newList);
        return PackIface(Errorf(
            "list", "can't assign %q to a list, expected another list",
            VTypeName(newList)
        ));
    }
    i64 begin = vbegin._int.i, end = vend._int.i;

    i64 len = ref.list.end - ref.list.begin;
    if (unlikely(begin > len || end > len || begin < -len - 1 || end < -len - 1)) {
        VRelease(ref);
        VRelease(newList);
        return PackIface(Errorf(
            "bound", "[%zd .. %zd]: index is out of bound (length is %zd)", begin, end, len
        ));
    }
    if (begin < 0) {
        begin += len;
    }
    if (end < 0) {
        end += len;
    }
    assert(begin >= 0 && end >= 0);
    if (unlikely(end < begin)) {
        VRelease(ref);
        VRelease(newList);
        return PackIface(Errorf(
            "bound", "[%zd .. %zd]: end is lower than begin", begin, end
        ));
    }

    isize newListLen = VLen(newList);
    isize extra = newListLen - (end - begin);
    Values result = ZValues(z, 1 + len + extra);
    result.len += len + extra;
    for (isize i = 0; i < begin; i++) {
        result.a[1 + i] = VUnBorrow(VIndexTake(ref, i));
    }
    for (isize i = 0; i < newListLen; i++) {
        result.a[1 + begin + i] = VUnBorrow(VIndexTake(newList, i));
    }
    for (isize i = end; i < len; i++) {
        result.a[1 + i + extra] = VUnBorrow(VIndexTake(ref, i));
    }
    VRelease(ref);
    VRelease(newList);
    return MkListFromValues(result);
}


Values VListValues(Value list) {
    assert(list.tag == VTList);

    Stored *s = UnpackTightPtr(list.list.ptr);
    return (Values){
        .a = &s->a[list.list.begin].v,
        .len = list.list.end - list.list.begin
    };
}

// VListAppend appends a single Value v to a list; if necessary, it grows
// the list first.
Value VListAppend(Zone *z, CONSUME Value ref, CONSUME Value v) {
    if (VZero(ref)) {
        ref = MkList(z, 0, 1);
    }
    assert(ref.tag == VTList);

    isize len = ref.list.end - ref.list.begin;
    if (VReadOnly(ref)) {
        Value new = ListCopy(z, ref, len + 1);
        VRelease(ref);
        ref = new;
    } 

    Stored *s = UnpackTightPtr(ref.list.ptr);
    if (ref.list.end >= s->size) {
        isize target = MIN((i64)STORED_MAX_SIZE, 2 * ((i64)len + 1) - 1);
        assert(target >= len + 1);

        Value new = ListCopy(z, ref, target);
        s = UnpackTightPtr(new.list.ptr);
        VRelease(ref);
        ref = new;
    }

    if (ref.list.end < s->refsEnd) {
        MSet(&s->a[ref.list.end], v);
    } else {
        s->refsEnd = ref.list.end + 1;
        s->a[ref.list.end].v = v;
    }
    ref.list.end += 1;
    return ref;
}

MemValuePtr vListAppend(Zone *z, MemValue *in, Error *err) {
    in->v = VListAppend(z, in->v, MkNull);
    return vListIndexUpdate(z, in, MkInt(-1), err);
}

struct listAppender {
    Value list;
    Zone *zone;
};
static Error listAppend(void *self, CONSUME Value v) {
    struct listAppender *appender = self;
    appender->list = VListAppend(appender->zone, appender->list, v);
    return NoError;
}

Value VListAdd(Zone *z, CONSUME Value list, CONSUME Value another) {
    isize anotherLen = VLen(another);
    isize target = VLen(list) + anotherLen;

    Stored *s = UnpackTightPtr(list.list.ptr);
    if (VReadOnly(list) || list.list.end + anotherLen > s->size) {
        Value new = ListCopy(z, list, target);
        VRelease(list);
        list = new;
        s = UnpackTightPtr(list.list.ptr);
    }

    struct listAppender appender = { list, z };
    Error err = VIterate(another, MkFunc(ValueIterator, listAppend, &appender));
    if (err.tab) {
        VRelease(appender.list);
        return PackIface(err);
    }
    return appender.list;    
}

Error VListAddMut(Zone *z, MemValue *m, CONSUME Value another) {
    Value out = VListAdd(z, MTake(m), another);
    if (IS(out, Error)) {
        return AS(out, Error);
    }
    MSet(m, out);
    return NoError;
}

Value vListMulInt(Zone *z, CONSUME Value list, CONSUME Value num) {
    defer { VRelease(list); VRelease(num); }

    VTRY(EXPECT_VTYPE(list, VList));
    VTRY(EXPECT_VTYPE(num, VInt));

    isize n = num._int.i;
    if (n < 0) {
        return PackIface(Errorf(
            "listNegMul", "can't multiply a list by a negative number %zd", n
        ));
    }

    isize oldLen = list.list.end - list.list.begin;
    Stored *s = UnpackTightPtr(list.list.ptr);
    MemValue *from = &s->a[list.list.begin];

    isize newLen = oldLen * n;
    assert(newLen < (isize)1 << 31);
    Stored *to = ZAlloc(z, VList, newLen);

    isize p = 0;
    for (isize i = 0; i < n; i++) {
        for (isize j = 0; j < oldLen; j++) {
            to->a[p++].v = VReference(from[j].v);
        }
    }

    assert(p == newLen);
    to->refsEnd = newLen;

    return (Value){.list = {
        .ptr = PackTightPtr(0, VTList, to),
        .begin = 0,
        .end = newLen,
    }};
}

Error VListIterate(Value CONSUME ref, ValueIterator it) {
    assert(ref.tag == VTList);
    Stored *ptr = UnpackTightPtr(ref.list.ptr);
    if (!ptr) {
        assert(ref.list.end == ref.list.begin);
        return NoError;
    }

    defer { VRelease(ref); };
    if (VReadOnly(ref)) {
        for (i32 i = ref.list.begin; i < ref.list.end; i++) {
            Error err = ICALL(it, Iterate, VBorrow(ptr->a[i].v));
            if (err.tab) {
                return ErrSkip(err, ErrStop);
            }
        }
        return NoError;
    }

    for (i32 i = ref.list.begin; i < ref.list.end; i++) {
        Error err = ICALL(it, Iterate, MTake(&ptr->a[i]));
        if (err.tab) {
            return ErrSkip(err, ErrStop);
        }
    }

    return NoError;
}

void VListGrow(Zone *z, MemValue *m, isize len) {
    isize cur = VListLen(m->v);
    for (i32 i = cur; i < len; i++) {
        m->v = VListAppend(z, m->v, MkNull);
    }
}
