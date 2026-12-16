// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <ctype.h>

#include "core/defer.h"
#include "core/reflection.h"
#include "core/hash.h"

#include "ast/ast.h"
#include "vm/alloc.h"
#include "vm/value.h"

Value MapAdd(Zone *z, Value CONSUME a, Value CONSUME b);

/*
 * Generic Maps
 */

struct mapHasher {
    u128 chain;
}; 

static Error mapHasherIteratee(void *self, Value CONSUME k, Value CONSUME v) {
    defer { VRelease(k); VRelease(v); }
    struct mapHasher *hasher = self;

    u128 chain = hasher->chain;
    chain = VTypeTab(k)->Hash(k, chain);
    chain = VTypeTab(v)->Hash(v, chain);
    hasher->chain = chain;

    return NoError;
}

u128 vGenericMapHash(Value in, u128 chain) {
    chain = Hash64(VLen(in), chain);
    struct mapHasher hasher = { chain }; 

    Error err = VIterate2(
        VBorrow(in), MkFunc(KeyValueIterator, mapHasherIteratee, &hasher)
    );
    if (err.tab) {
        Panicf("can't iterate on a map: %w", err);
    }
    return hasher.chain;
}

struct mapFormatter {
    Writer w;
    struct Format fmt;
    bool first;
};

static Error mapJSONer(void *self, Value CONSUME k, Value CONSUME v) {
    defer { VRelease(k); VRelease(v); }

    struct mapFormatter *f = self;
    if (f->first) {
        f->first = false;
    } else {
        TRY(FPutLit(", ", f->w));
    }

    return UNTIL_ERROR(
        VTypeTab(k)->ToJSON(k, f->w),
        FPutLit(": ", f->w),
        VTypeTab(v)->ToJSON(v, f->w)
    );
}

Error vGenericMapToJSON(Value in, Writer w) {
    struct mapFormatter jsoner = { .w = w, .first = true };
    return UNTIL_ERROR(
        FPutLit("{", w),
        VIterate2(VBorrow(in), MkFunc(KeyValueIterator, mapJSONer, &jsoner)),
        FPutLit("}", w)
    );
}

static bool simpleKey(Str s) {
    if (s.len == 0) {
        return false;
    }

    if (!isalpha(s.a[0])) {
        return false;
    }
    for (int i = 1; i < s.len; i++) {
        if (!isalnum(s.a[i]) && s.a[i] != '_') {
            return false;
        }
    }

    return true;
}

static Error mapFormatter(void *self, Value CONSUME k, Value CONSUME v) {
    defer { VRelease(k); VRelease(v); }

    struct mapFormatter *f = self;
    if (f->first) {
        f->first = false;
    } else {
        TRY(FPutLit(", ", f->w));
    }

    if (VIsStr(k) && simpleKey(VStrRef(&k))) {
        TRY(FPuts(VStrRef(&k), f->w));
    } else if (VIsStr(k)) {
        TRY(VTypeTab(k)->Format(k, f->fmt, f->w));
    } else if (VType(k) == VInt || VType(k) == VFloat) {
        TRY(VTypeTab(k)->Format(k, f->fmt, f->w));
    } else {
        TRY(FPutLit("(", f->w));
        TRY(VTypeTab(k)->Format(k, f->fmt, f->w));
        TRY(FPutLit(")", f->w));
    }

    return UNTIL_ERROR(
        FPutLit(": ", f->w),
        VTypeTab(v)->Format(v, f->fmt, f->w)
    );
}

Error vGenericMapFormat(Value in, struct Format fmt, Writer w) {
    struct mapFormatter formatter = { w, fmt, true };
    return UNTIL_ERROR(
        FPutLit("{ ", w),
        VIterate2(VBorrow(in), MkFunc(KeyValueIterator, mapFormatter, &formatter)),
        FPutLit(" }", w)
    );
}

static Error mapPretty(void *self, Value CONSUME k, Value CONSUME v) {
    defer { VRelease(k); VRelease(v); }

    RichList  list  = *(RichList *)self;
    RichBlock block = { list.tab->RichBlock, list.self };

    TRY(ICALL(list, Item, (Style){}));

    if (VIsStr(k) && simpleKey(VStrRef(&k))) {
        TRY(RichPrint(block, KEY_STYLE, VStrRef(&k)));
    } else if (VIsStr(k)) {
        TRY(VTypeTab(k)->Pretty(k, block));
    } else if (VType(k) == VInt || VType(k) == VFloat) {
        TRY(VTypeTab(k)->Pretty(k, block));
    } else {
        TRY(RichPrint(block, "("));
        TRY(VTypeTab(k)->Pretty(k, block));
        TRY(RichPrint(block, ")"));
    }

    return UNTIL_ERROR(
        RichPrint(block, NO_BREAK, ":", " "),
        VTypeTab(v)->Pretty(v, block)
    );
}

Error vGenericMapPretty(Value in, RichBlock b) {
    RichList list = ICALL(b, List, MAP_STYLE);
    Error err = VIterate2(
        VBorrow(in), MkFunc(KeyValueIterator, mapPretty, &list)
    );
    return ErrJoin(err, ICALL(b, EndList, list));
}

struct cmp {
    Value other;
    bool result;
};

static Error mapKeyEq(void *self, Value k, Value v) {
    struct cmp *cmp = self;
    Value v2 = VTypeTab(cmp->other)->Index(cmp->other, k);
    if (!VEqual(v, v2)) {
        cmp->result = false;
        return ErrStop;
    }
    return NoError;
}

bool vGenericMapEqual(Value a, Value b) {
    if (VLen(a) != VLen(b)) {
        return false;
    }

    struct cmp cmp = {
        .other = VBorrow(b),
        .result = true,
    };
    Error err = VIterate2(VBorrow(a), MkFunc(KeyValueIterator, mapKeyEq, &cmp));
    if (ErrSkip(err, ErrStop).tab) {
        PANICF("%w", err);
    }
    
    return cmp.result;
}

Value vGenericMapEq(Zone *, Value CONSUME a, Value CONSUME b) {
    defer { VRelease(a); VRelease(b); }
    return MkBool(vGenericMapEqual(a, b));
}

i8 vGenericMapCompare(Value a, Value b) {
    KVIteratorSpace spaceA, spaceB;
    KVIterator itA = VTypeTab(a)->MkKVIterator(VBorrow(a), &spaceA);
    KVIterator itB = VTypeTab(b)->MkKVIterator(VBorrow(b), &spaceB);
    defer { FREE(itA); FREE(itB); }

    while (ICALL(itA, HasMore) && ICALL(itB, HasMore)) {
        Value2 left = ICALL(itA, Next);
        Value2 right = ICALL(itB, Next);
        i8 cmp = VCompare(left._1, right._1);
        if (cmp != 0) {
            return cmp;
        }
        cmp = VCompare(left._2, right._2);
        if (cmp != 0) {
            return cmp;
        }
    }

    return CMP((i8)ICALL(itA, HasMore), (i8)ICALL(itB, HasMore));
}

Value vGenericMapCmp(Zone *, Value CONSUME a, Value CONSUME b) {
    defer { VRelease(a); VRelease(b); }
    return MkInt(vGenericMapCompare(a, b));
}

void MMapSet(Zone *z, MemValue *map, CONSUME Value key, CONSUME Value val) {
    Error err = {};
    MemValuePtr ptr = VTypeTab(map->v)->IndexUpdate(z, map, key, &err);
    if (err.tab) {
        Panicf("can't update a map: %w", err);
    }
    MSet(ptr, val);
}

Value MMapGet(MemValue *map, Value key) {
    return VTypeTab(map->v)->Index(VBorrow(map->v), key);
}

/*
 * There are two implementations of map, both based on core/HashMap:
 *
 *   - VHashMap is a simple wrapper around core/HashMap for Value,
 *     so it uses VRelease, VBorrow, VHash, and others. When iterated,
 *     items will appear in an unknown order. VHashMap keeps both key
 *     and value inside core/HashMap bucket, and therefore the stored
 *     object contains just buckets.
 *
 *   - VOrderedMap, is also a wrapper of core/HashMap, but it keeps
 *     double-linked list of items in the insertion order.
 *
 * In both cases, maps are located in a single stored object that
 * can keep a certain number of items with no allocations -- the capacity 
 * of this map. Further insertion will trigger map grows, which will
 * allocate a bigger stored object with 2x capacity. Similar to golang,
 * there is no shrinking.
 *
 */

static always_inline PURE u64 HashMapMemValue2Hash(const MemValue *m) {
    Value v = m->v;
    v.borrow = true;
    return VTypeTab(v)->Hash(v, HashSeed).low;
}

static always_inline PURE bool HashMapMemValue2Equal(const MemValue *a, const MemValue *b) {
    return VEqual(a->v, b->v);
}

static always_inline void HashMapMemValue2CopyKey(MemValue *dst, MemValue *src) {
    dst->v = MTake(src);
}

static always_inline void HashMapMemValue2ItemFree(MemValue *k, MemValue *v) {
    MClean(k);
    MClean(v);
}

#define NAME  HashMapMemValue2
#define KEY   MemValue
#define VALUE MemValue
#include "core/hashmap.inc"

struct ALIGN32 SHashMap {
    STORED_HEADER;

    HashMapMemValue2Table table;
};

static void freeSHashMap(void *self);
static void freeDecSHashMap(void *self);
IMPLEMENT_CUSTOM(Freer, VHashMapFreer, Stored)
    .Free = freeSHashMap,
END_IMPLEMENT
IMPLEMENT_CUSTOM(Freer, VHashMapFreerDec, Stored)
    .Free = freeDecSHashMap,
END_IMPLEMENT

Value MkHashMap(Zone *z, i32 cap) {
    usize request = HASH_MAP_SIZE(HashMapMemValue2, MAX(1, cap));
    struct SHashMap *s = (void *)ZAlloc(z, VHashMap, 1 + request / sizeof(Value));
    HashMapMemValue2 map = NewHashMapMemValue2(&s->table, request);    
    return (Value){.ref = {
        .hdr = VTDTorHdr(VHashMap),
        .data16[0] = map.sizeExp,
        .data16[1] = 0,
        .ptr = (void *)s,
    }};
}

isize VHashMapLen(Value map) {
    struct SHashMap *s = (void *)map.ref.ptr;
    return s->table.len;
}

Value vHashMapIn(Value in, Value key) {
    struct SHashMap *s = (void *)in.ref.ptr;
    HashMapMemValue2 hash = { &s->table, in.ref.data16[0] };
    MemValue k = { VBorrow(key) };
    MemValue *v = HashMapMemValue2Lookup(hash, &k);
    return MkBool(v != NULL);
}

Value VHashMapIndex(CONSUME Value in, Value key) {
    defer { VRelease(in); }

    struct SHashMap *s = (void *)in.ref.ptr;
    HashMapMemValue2 hash = { &s->table, in.ref.data16[0] };
    MemValue k = { VBorrow(key) };
    MemValue *v = HashMapMemValue2Lookup(hash, &k);
    if (!v) {
        return PackIface(ErrKeyNotFound);
    }

    if (VReadOnly(in)) {
        return MBorrow(v);
    } else {
        return MTake(v);
    }
}

MemValuePtr VHashMapIndexUpdate(Zone *z, MemValue *m, CONSUME Value key, Error *err) {
    struct SHashMap *s = (void *)m->v.ref.ptr;    
    HashMapMemValue2 hash = { &s->table, m->v.ref.data16[0] };

    if (VReadOnly(m->v) || HashMapMemValue2ShouldGrow(hash)) {
        struct SHashMap *old = (void *)m->v.ref.ptr;    
        Value new = MkHashMap(z, old->table.len + 1);
        MSet(m, MapAdd(z, new, MTake(m)));
    }

    s = (void *)m->v.ref.ptr;    
    hash = (HashMapMemValue2){ &s->table, m->v.ref.data16[0] };

    MemValue k = { VUnBorrow(key) };
    defer { VRelease(k.v); }
    return HashMapMemValue2Update(hash, &k);
}

static void freeSHashMap(void *stored) {
    struct SHashMap *s = stored;
    HashMapMemValue2 hash = { &s->table, s->table.sizeExp };
    HashMapMemValue2Reset(hash);
    ZFree(stored);
}
static void freeDecSHashMap(void *stored) {
    SReleaseWithFreer(stored, &VHashMapFreer);
}

/*
 * HashMap Iterator (hmit)
 */

typedef union {
    KVIteratorSpace space;
    struct {
        Value map;
        usize spot;
    };
} hmit;

static bool hmitHasMore(void *self) {
    hmit *it = self;
    return it->spot != 0;
}

static Value2 hmitNext(void *self) {
    hmit *it = self;

    assert(it->spot != 0);

    struct SHashMap *s = (void *)it->map.ref.ptr;
    HashMapMemValue2 hash = { &s->table, it->map.ref.data16[0] };

    MemValue *k = HashMapMemValue2KeyFromSpot(hash, it->spot);
    MemValue *v = HashMapMemValue2ValueFromSpot(hash, it->spot);
    it->spot = HashMapMemValue2NextSpot(hash, it->spot);

    return (Value2){ MBorrow(k), MBorrow(v) };
}

static void hmitFree(void *self) {
    hmit *it = self;
    VRelease(it->map);
}

IMPLEMENT_PROTO(KVIterator, HashMapKVIterator, hmit);
IMPLEMENT_CUSTOM(KVIterator, HashMapKVIterator, hmit)
    .HasMore = hmitHasMore,
    .Next = hmitNext,
    .Free = hmitFree,
END_IMPLEMENT

KVIterator vHashMapMkKVIterator(Value CONSUME v, KVIteratorSpace *space) {
    struct SHashMap *s = (void *)v.ref.ptr;
    if (s == NULL) {
        return MkIface(EmptyKVIterator, (Empty *)NULL);
    }
    HashMapMemValue2 hash = { &s->table, v.ref.data16[0] };

    hmit *it = (void *)space;
    it->map = v;
    it->spot = HashMapMemValue2NextSpot(hash, 0);
    return MkIface(HashMapKVIterator, it);
}

/*
 * VOrderedMap
 */

typedef struct {
    MemValue value;
    usize prev, next;
} orderedValue;

static always_inline u64  orderedMapHash(const MemValue *m);
static always_inline bool orderedMapEqual(const MemValue *a, const MemValue *b);
static always_inline void orderedMapCopyKey(MemValue *dst, MemValue *src);
static always_inline void orderedMapItemFree(MemValue *k, orderedValue *v);

#define NAME  orderedMap
#define KEY   MemValue
#define VALUE orderedValue
#include "core/hashmap.inc"

struct ALIGN32 SOrderedMap {
    STORED_HEADER;

    usize first, last;

    orderedMapTable table;
};

static always_inline u64 orderedMapHash(const MemValue *m) {
    Value v = m->v;
    v.borrow = true;
    return VTypeTab(v)->Hash(v, HashSeed).low;
}

static always_inline bool orderedMapEqual(const MemValue *a, const MemValue *b) {
    return VEqual(a->v, b->v);
}

static always_inline void orderedMapCopyKey(MemValue *dst, MemValue *src) {
    dst->v = MTake(src);
}

static always_inline void orderedMapItemFree(MemValue *k, orderedValue *v) {
    MClean(k);
    MClean(&v->value);
}

static void freeSOrderedMap(void *self);
static void freeDecSOrderedMap(void *self);
IMPLEMENT_CUSTOM(Freer, VOrderedMapFreer, Stored)
    .Free = freeSOrderedMap,
END_IMPLEMENT
IMPLEMENT_CUSTOM(Freer, VOrderedMapFreerDec, Stored)
    .Free = freeDecSOrderedMap,
END_IMPLEMENT

Value MkMap(Zone *z, isize cap) {
    usize request = HASH_MAP_SIZE(orderedMap, MAX((isize)1, cap));
    struct SOrderedMap *s = (void *)ZAlloc(z, VOrderedMap, 1 + request / sizeof(Value));
    orderedMap map = NeworderedMap(&s->table, request);    
    return (Value){.ref = {
        .hdr = VTDTorHdr(VOrderedMap),
        .data16[0] = map.sizeExp,
        .data16[1] = 0,
        .ptr = (void *)s,
    }};
}

Value MkMapFromStr2s(Zone *z, Str2s keyValues) {
    MemValue m = { MkMap(z, keyValues.len) };

    for (i32 i = 0; i < keyValues.len; i++) {
        Str2 kv = IDX(keyValues, i);
        MMapSet(z, &m, MkStr(z, kv._1), MkStr(z, kv._2));
    }

    return m.v;
}

isize vOrderedMapLen(Value map) {
    struct SOrderedMap *s = (void *)map.ref.ptr;
    if (!s) {
        return 0;
    }
    return s->table.len;
}

Value vOrderedMapIn(Value in, Value key) {
    struct SOrderedMap *s = (void *)in.ref.ptr;
    if (!s) {
        return MkBool(false);
    }
    orderedMap hash = { &s->table, in.ref.data16[0] };
    MemValue k = { VBorrow(key) };
    orderedValue *v = orderedMapLookup(hash, &k);
    return MkBool(v != NULL);
}

Value vOrderedMapIndex(CONSUME Value in, Value key) {
    defer { VRelease(in); }

    struct SOrderedMap *s = (void *)in.ref.ptr;
    if (!s) {
        return MkNull;
    }

    orderedMap hash = { &s->table, in.ref.data16[0] };
    MemValue k = { VBorrow(key) };
    orderedValue *ov = orderedMapLookup(hash, &k);
    if (!ov) {
        return PackIface(ErrKeyNotFound);
    }

    if (VReadOnly(in)) {
        return MBorrow(&ov->value);
    } else {
        return MTake(&ov->value);
    }
}

MemValuePtr vOrderedMapIndexUpdate(Zone *z, MemValue *m, CONSUME Value key, Error *err) {
    if (!m->v.ref.ptr) {
        m->v = MkMap(z, 1);
    }
    struct SOrderedMap *s = (void *)m->v.ref.ptr;    
    orderedMap hash = { &s->table, m->v.ref.data16[0] };

    if (VReadOnly(m->v) || orderedMapShouldGrow(hash)) {
        struct SOrderedMap *old = (void *)m->v.ref.ptr;    
        Value new = MkMap(z, old->table.len + 1);
        MSet(m, MapAdd(z, new, MTake(m)));

        s = (void *)m->v.ref.ptr;
        hash = (orderedMap){ &s->table, m->v.ref.data16[0] };
    }

    MemValue k = { VUnBorrow(key) };
    defer { VRelease(k.v); }
    orderedValue *ov = orderedMapUpdate(hash, &k);
    usize spot = orderedMapToSpot(hash, ov);

    if (ov->prev == 0 && ov->next == 0) {
        if (s->first == 0) {
            s->first = spot;
        }
        if (s->last != 0 && s->last != spot) {
            orderedValue *prev = orderedMapValueFromSpot(hash, s->last);
            prev->next = spot;
            ov->prev = s->last;
        }
        s->last = spot;
    }

    return &ov->value;
}

static void freeSOrderedMap(void *stored) {
    struct SOrderedMap *s = stored;
    orderedMap hash = { &s->table, s->table.sizeExp };
    orderedMapReset(hash);
    ZFree(stored);
}

static void freeDecSOrderedMap(void *stored) {
    SReleaseWithFreer(stored, &VOrderedMapFreer);
}

/*
 * OrderedMapIterator (omit)
 */
typedef union {
   KVIteratorSpace space;
   struct {
       Value map;
       usize spot;
   };
} omit;

static bool omitHasMore(void *self) {
    omit *it = self;
    return it->spot != 0;
}

static Value2 omitNext(void *self) {
    omit *it = self;
    assert(it->spot != 0);

    struct SOrderedMap *s = (void *)it->map.ref.ptr;
    orderedMap hash = { &s->table, it->map.ref.data16[0] };

    MemValue *k = orderedMapKeyFromSpot(hash, it->spot);
    orderedValue *ov = orderedMapValueFromSpot(hash, it->spot);
    it->spot = ov->next;

    return (Value2){ MBorrow(k), MBorrow(&ov->value) };
}

static void omitFree(void *self) {
    omit *it = self;
    VRelease(it->map);
}

IMPLEMENT_PROTO(KVIterator, orderedMapKVIterator, omit);
IMPLEMENT_CUSTOM(KVIterator, orderedMapKVIterator, omit)
    .HasMore = omitHasMore,
    .Next    = omitNext,
    .Free    = omitFree,
END_IMPLEMENT

KVIterator vOrderedMapMkKVIterator(Value CONSUME map, KVIteratorSpace *space) {
    struct SOrderedMap *s = (void *)map.ref.ptr;
    if (s == NULL || s->first == 0) {
        VRelease(map);
        return MkIface(EmptyKVIterator, (Empty *)NULL);
    }

    omit *it = (void *)space;
    it->map = map;
    it->spot = s->first;
    return MkIface(orderedMapKVIterator, it);
}

/*
 * Operations
 */

struct mapAppender {
    Zone    *zone;
    MemValue map;
};

static Error mapAppend(void *self, Value CONSUME k, Value CONSUME v) {
    struct mapAppender *appender = self;
    MemValue *map = &appender->map;
    MMapSet(appender->zone, map, k, v);
    return NoError;
}

Value MapAdd(Zone *z, Value CONSUME a, Value CONSUME b) {
    struct mapAppender appender = { z };
    KeyValueIterator it = MkFunc(KeyValueIterator, mapAppend, &appender);

    if (VReadOnly(a)) {
        if (VType(a) == VHashMap) {
            appender.map.v = MkHashMap(z, VLen(a) + VLen(b));
        } else {
            appender.map.v = MkMap(z, VLen(a) + VLen(b));
        }
        SHOULD_PASS(VIterate2(a, it));
    } else {
        appender.map.v = a;
    }

    SHOULD_PASS(VIterate2(b, it));
    return MTake(&appender.map);
}

Error MapAddMut(Zone *z, MemValue *m, Value CONSUME b) {
    Value a = MTake(m);
    if (VZero(a)) {
        MSet(m, b);
        return NoError;
    }

    Value out = MapAdd(z, a, b);
    if (unlikely(IS(out, Error))) {
        return AS(out, Error);
    }
    MSet(m, out);
    return NoError;
}

struct mapKeyer {
    Values out;
};

static Error mapGatherKeys(void *self, Value CONSUME k, Value CONSUME v) {
    struct mapKeyer *keyer = self;
    APPEND(keyer->out, VUnBorrow(k));
    VRelease(v);
    return NoError;
}

Value MapKeys(Zone *z, Value CONSUME m) {
    struct mapKeyer keyer = {
        .out = ZValues(z, VLen(m)),
    };
    Error err = VIterate2(m, MkFunc(KeyValueIterator, mapGatherKeys, &keyer));
    if (err.tab) {
        return PackIface(err);
    }
    return MkListFromValues(keyer.out);
}
