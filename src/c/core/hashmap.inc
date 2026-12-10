// HashMap is an open addressing swiss-table-like hash table implementation
// suitable for embedding into other types. The design objective is to have
// a latency of a single memory lookup by having a really small header that
// is stored on the user side.
//
// HashMap doesn't do any allocations, instead memory is supposed to be
// allocated and freed by user. It also means that HashMap_Insert doesn't grow
// the table, instead user should call HashMap_ShouldGrow after insert or
// delete were done and make a migration shortly, if necessary.
//
// It's intended for a single thread use, however multiple silmultenious reads
// are okay.

#include <math.h>

#include "core/buffered_io.h"
#include "core/simd.h"

#if !defined(KEY) || !defined(VALUE) || !defined(NAME)
#   error "KEY, VALUE, NAME, all 3 must be defined for the hashmap"
#endif

#define HashMap(suffix)       PASTE(NAME, suffix)
#define HashMapPrefix(prefix) PASTE(prefix, NAME)

// function prototypes, user should provide an implementation for them
static u64 HashMap(Hash)(const KEY *key) PURE;
static bool HashMap(Equal)(const KEY *inserted, const KEY *current) PURE;
static void HashMap(CopyKey)(KEY *dst, KEY *src);
static void HashMap(ItemFree)(KEY *key, VALUE *value);

/*
 * The implementation is inspired by swiss table hash table and
 * golang's hashmap. Knowing their ideas makes reading this easier.
 *
 * The whole hash table sits in one `space` that consists of buckets.
 * The number of buckets is a power of 2, each bucket can hold of up
 * to 16 key-value pairs.
 *
 * After computing hash for an item's key, its lower 7 bit are set
 * aside, the rest is used to find a bucket.
 *
 * Each bucket has a space for 16 items and a control vector. Control
 * vector has 16 bytes, one to keep an information about each of the
 * items of the bucket: 1 bit marks that item is actually stored and 7
 * bits to keep its hash'es lower 7 bit (that was set aside in the
 * previous paragraph).
 *
 * The 7 bit hash in the control vector has doesn't really improve the
 * asymptotic, but it's a very cheap way to resolve collisions and its
 * straightforward to vectorize/SIMDify them.
 *
 * Up to 16 collisions can be handled by a single bucket, however if
 * there are 17 or more collisions, they overflow to the following
 * bucket (wrapping to the beginning, if necessary). However, given
 * that a hash function is good and load factor is kept below 75%,
 * overflows should be a very rare event.
 *
 * A control vector has sixteen byte, one for each item space, each
 * can be in one of the 3 states:
 *   - 0b0000_0000 -- item space is empty;
 *   - 0b0000_0001 -- item space is empty, but the bucket overall 
 *     is full, search needs to be continued in the next bucket
 *   - 0b1XXX_XXXX -- the least first bit is 1, the rest keeps
 *     7 bit hash value of a stored item.
 */
typedef struct HashMap(Bucket) {
    /* private */
    u8    control[16] ALIGN16;
    KEY   key[16];
    VALUE value[16];
} HashMap(Bucket);

typedef struct HashMap(Table) {
    /* public */
    isize len, growAt;
    u8 sizeExp;
    /* private */
    HashMap(Bucket) buckets[];
} HashMap(Table);

typedef struct NAME {
    /* public */
    HashMap(Table) *table;   // matches the original `space` pointer
    u8              sizeExp; // len(buckets) == 2**sizeExp
} NAME;

#ifndef HASH_MAP_BUCKETS
#   define HASH_MAP_BUCKETS(cap) ROUNDUP2((cap + 15)/16 * 4/3)
#endif

// HASH_MAP_SIZE returns how much space is needed to host `cap` elements.
#ifndef HASH_MAP_SIZE
#   define HASH_MAP_SIZE(name, cap) (                       \
        sizeof(PASTE(name, Table))                          \
        +                                                   \
        sizeof(PASTE(name, Bucket)) * HASH_MAP_BUCKETS(cap) \
    )
#endif

#ifndef NEW_STATIC_HASH_MAP
#   define NEW_STATIC_HASH_MAP(name, cap)                   \
        (name){                                             \
            (void *)(                                       \
                name##Table[ HASH_MAP_SIZE(name, cap) / sizeof(name##Table) ]            \
            ){},                                            \
            __builtin_ctz(HASH_MAP_BUCKETS(cap))            \
        }
#endif

// New_HashMap takes an allocated space of size `size` and return a HashMap. The
// `size` should be estimated by HASH_MAP_SIZE function.
static MAYBE_UNUSED NAME HashMapPrefix(New)(void *space, isize size) {
    isize buckets = (size - sizeof(HashMap(Table))) / sizeof(HashMap(Bucket));
    assert(__builtin_popcount(buckets) == 1);

    NAME out = (NAME){
        .table = space,
        .sizeExp = __builtin_ctz(buckets),
    };
    out.table->len = 0;
    out.table->sizeExp = out.sizeExp;  
    out.table->growAt = buckets * 16 / 4 * 3;
    return out;
}

static MAYBE_UNUSED void HashMap(Init)(NAME map) {
    assert(map.table);
    assert(map.sizeExp);
    isize buckets = (isize)1 << map.sizeExp;
    map.table->sizeExp = map.sizeExp;
    map.table->growAt = buckets * 16 / 4 * 3;
}

static inline VALUE *HashMap(LookupEx)(NAME map, KEY *key, u64 hash);
static inline VALUE *HashMap(UpdateEx)(NAME map, KEY *key, u64 hash);
static        void   HashMap(DeleteEx)(NAME map, KEY *key, u64 hash);
static        void   HashMap(Reset)(NAME map);
static        void   HashMap(LimitExceeded)(NAME map) COLD NORETURN;
static        Error  HashMap(PrintStats)(NAME map, Writer w);
static        void   HashMap(DeleteEx)(NAME map, KEY *key, u64 hash);

static always_inline VALUE *HashMap(Update)(NAME map, KEY *key) {
    return HashMap(UpdateEx)(map, key, HashMap(Hash)(key));
}
static always_inline VALUE *HashMap(Lookup)(NAME map, KEY *key) {
    return HashMap(LookupEx)(map, key, HashMap(Hash)(key));
}
static always_inline void HashMap(Delete)(NAME map, KEY *key) {
    return HashMap(DeleteEx)(map, key, HashMap(Hash)(key));
}

// HashMap_ShouldGrow returns 0, if the map doesn't need to be grown, otherwise
// it returns the ideal size for a new allocation.
static always_inline isize HashMap(ShouldGrow)(NAME map) {
    if (unlikely(map.table->len >= map.table->growAt)) {
        return HASH_MAP_SIZE(PASTE1(NAME), map.table->len);
    }
    return 0;
}

// HashMap*LookupEx and HashMap*UpdateEx return a pointer that is valid until
// next HashMap* call

static inline VALUE *HashMap(LookupEx)(NAME map, KEY *key, u64 hash) {
    u8x16 search     = u8x16Init((hash & 0x7F) | 0x80);
    usize bucketMask = ((usize)1 << map.sizeExp) - 1;
    usize bucketID   = (hash >> 7) & bucketMask;
    for (
        usize limit = 0;
        limit <= bucketMask;
        limit++, bucketID = (bucketID + 1)&bucketMask
    ) {
        HashMap(Bucket) *bucket = &map.table->buckets[bucketID];
        u8x16 control = u8x16Load(&bucket->control);
        u16 found = u8x16EqualMask(control, search);
        for (; found; found &= found-1) {
            i32 i = __builtin_ctz(found);
            if (HashMap(Equal)(key, &bucket->key[i])) {
                return &bucket->value[i];
            }
        }
        if (u8x16EqualMask(control, u8x16Zero())) {
            return NULL;
        }
    }

    return NULL;
}

static inline VALUE *HashMap(UpdateEx)(NAME map, KEY *key, u64 hash) {
    u8x16 search     = u8x16Init((hash & 0x7F) | 0x80);
    usize bucketMask = ((usize)1 << map.sizeExp) - 1;
    usize bucketID   = (hash >> 7) & bucketMask;

    struct { HashMap(Bucket) *bucket; u8 pos; } spot = {};

    for (
        usize limit = 0;
        limit <= bucketMask;
        limit++, bucketID = (bucketID + 1)&bucketMask
    ) {
        HashMap(Bucket) *bucket = &map.table->buckets[bucketID];
        u8x16 control = u8x16Load(&bucket->control);

        // search for the key
        u16 found = u8x16EqualMask(control, search);
        for (; found; found &= found-1) {
            i32 i = __builtin_ctz(found);
            if (HashMap(Equal)(key, &bucket->key[i])) {
                // TODO: migrate, if there is a spot before
                return &bucket->value[i];
            }
        }

        // search for an empty spot
        u16 empty = u8x16EqualMask(control, u8x16Zero());
        if (empty) {
            i32 i;
            if (spot.bucket) {
                bucket = spot.bucket;
                i = spot.pos;
            } else {
                i = __builtin_ctz(empty);
            }
            map.table->len++;

            bucket->control[i] = (hash & 0x7F) | 0x80;
            memset(&bucket->key[i],   0, sizeof(KEY));
            memset(&bucket->value[i], 0, sizeof(VALUE));
            HashMap(CopyKey)(&bucket->key[i], key);
            return &bucket->value[i];
        }

        // no empty spots, proceed to the next bucket

        if (spot.bucket == NULL) {
            // check if current bucket has an unused spot
            u16 unused = u8x16EqualMask(control, u8x16Init(1));
            if (unused) {
                spot.bucket = bucket;
                spot.pos = __builtin_ctz(unused);
            }
        }
    }

    HashMap(LimitExceeded)(map);
}

static void HashMap(DeleteEx)(NAME map, KEY *key, u64 hash) {
    u8x16 search     = u8x16Init((hash & 0x7F) | 0x80);
    usize bucketMask = ((usize)1 << map.sizeExp) - 1;
    usize bucketID   = (hash >> 7) & bucketMask;

    for (usize limit = 0; limit <= bucketMask; limit++, bucketID = (bucketID + 1)&bucketMask) {
        HashMap(Bucket) *bucket = &map.table->buckets[bucketID];
        u8x16 control = u8x16Load(&bucket->control);

        u16 emptyMask = u8x16EqualMask(control, u8x16Zero());

        u16 found = u8x16EqualMask(control, search);
        for (; found; found &= found - 1) {
            u32 i = __builtin_ctz(found);
            if (HashMap(Equal)(key, &bucket->key[i])) {
                HashMap(ItemFree)(&bucket->key[i], &bucket->value[i]);
                map.table->len--;

                bucket->control[i] = emptyMask ? 0 : 1;
                return;
            }
        }
    }
}

static MAYBE_UNUSED usize HashMap(ToSpot)(NAME map, VALUE *v) {
    uintptr_t diff = (void *)v - (void *)map.table->buckets;
    usize bucketID = diff / sizeof(HashMap(Bucket));
    usize spot     = diff % sizeof(HashMap(Bucket));
    spot -= offsetof(HashMap(Bucket), value);
    spot /= sizeof(VALUE);
    
    assert(bucketID < (1 << map.sizeExp));
    assert(spot < 16);
    assert(&map.table->buckets[bucketID].value[spot] == v);
    return (bucketID << 5) | (spot << 1) | 1;
}

static MAYBE_UNUSED KEY   *HashMap(KeyFromSpot)(NAME map, usize spot) {
    assert(spot);
    return &map.table->buckets[spot >> 5].key[(spot >> 1) & 0xF];
}
static MAYBE_UNUSED VALUE *HashMap(ValueFromSpot)(NAME map, usize spot) {
    assert(spot);
    return &map.table->buckets[spot >> 5].value[(spot >> 1) & 0xF];
}

static MAYBE_UNUSED usize HashMap(NextSpot)(NAME map, usize spot) {
    isize buckets = (isize)1 << map.sizeExp;
    usize bucketID = spot >> 5;
    if (spot != 0) {
        spot = ((spot >> 1) & 0xF) + 1;
    }
    for (; bucketID < buckets; bucketID++) {
        HashMap(Bucket) *bucket = &map.table->buckets[bucketID];
        for (; spot < 16; spot++) {
            if (bucket->control[spot] > 1) {
                return (bucketID << 5) | (spot << 1) | 1;
            }
        }
        spot = 0;
    }
    return 0;
}

static always_inline Error HashMap(ForEach)(
    NAME map, 
    Error it(void *self, const KEY *k, VALUE *v),
    void *itSelf
) {
    isize buckets = (isize)1 << map.sizeExp;
    u8x16 two = u8x16Init(0x02);

    for (isize bucketID = 0; bucketID < buckets; bucketID++) {
        HashMap(Bucket) *bucket = &map.table->buckets[bucketID];
        u8x16 control = u8x16Load(&bucket->control);

        u16 mask = u8x16Mask(u8x16GreaterOrEqual(control, two));
        for (; mask; mask &= mask - 1) {
            u32 i = __builtin_ctz(mask);
            Error err = it(itSelf, &bucket->key[i], &bucket->value[i]);
            if (err.tab) {
                return ErrSkip(err, ErrStop);
            }
        }
    }

    return NoError;
}

static MAYBE_UNUSED void HashMap(Reset)(NAME map) {
    isize buckets = (isize)1 << map.sizeExp;
    u8x16 two = u8x16Init(0x02);

    for (isize bucketID = 0; bucketID < buckets; bucketID++) {
        HashMap(Bucket) *bucket = &map.table->buckets[bucketID];
        u8x16 control = u8x16Load(&bucket->control);
        u8x16Store(&bucket->control, u8x16Zero());

        u16 mask = u8x16Mask(u8x16GreaterOrEqual(control, two));
        for (; mask; mask &= mask - 1) {
            u32 i = __builtin_ctz(mask);
            HashMap(ItemFree)(&bucket->key[i], &bucket->value[i]);
        }
    }

    map.table->len = 0;
}

static MAYBE_UNUSED T2(isize, isize) HashMap(Stats)(NAME map) {
    isize buckets = (isize)1 << map.sizeExp;
    usize bucketMask = ((usize)1 << map.sizeExp) - 1;

    isize bucketOverflows = 0;
    isize bucketCollisions = 0;

    for (isize i = 0; i < buckets; i++) {
        HashMap(Bucket) *bucket = &map.table->buckets[i];
        for (i8 j = 0; j < 16; j++) {
            if (bucket->control[j] < 2) {
                continue;
            }
            u64 hash = HashMap(Hash)(&bucket->key[j]);
            usize bucketID   = (hash >> 7) & bucketMask;
            if (i != bucketID) {
                bucketOverflows++;
            }

            for (i8 k = 0; k < j; k++) {
                if (bucket->control[k] < 2) {
                    continue;
                }
                if (bucket->control[k] == bucket->control[j]) {
                    bucketCollisions++;
                    break;
                }
            }
        }
    }

    return (T2(isize, isize)){ bucketOverflows, bucketCollisions };
}

static Error HashMap(PrintStats)(NAME map, Writer w) {
    TRY(FPrintf(w, "%s at %p (2**%d)\n", PASTE_S(NAME), map.table, map.sizeExp));

    isize buckets = (isize)1 << map.sizeExp;
    isize len = map.table->len;
    TRY(FPrintf(w,
        "len = %zd, buckets = %zd, max len = %zd, cap = %zd\n", 
        len, buckets,
        buckets * 16,
        buckets * 16 * 3 / 4
    ));

    TRY(FPrintf(w,
        "bucket size  = %4zd, key size  = %2zd, value size  = %2zd\n",
        sizeof(HashMap(Bucket)), sizeof(KEY), sizeof(VALUE)
    ));
    TRY(FPrintf(w,
        "bucket align = %4zd, key align = %2zd, value align = %2zd\n",
        alignof(HashMap(Bucket)), alignof(KEY), alignof(VALUE)
    ));

    static Str units[] = { S("KB"), S("MB"), S("GB") };
    i8 unit = 0;
    f64 total = sizeof(HashMap(Table)) + buckets*sizeof(HashMap(Bucket));
    f64 totalInUnits = total / 1024;
    while (unit + 1 < ARRAY_LEN(units) && totalInUnits > 10240) {
        totalInUnits /= 1024.0;
        unit++;
    }

    TRY(FPrintf(w, "total size = %.3f%s\n", totalInUnits, units[unit]));
    TRY(FPrintf(w,
        "load = %.1f%%, size of keys / total = %.1f%%, overhead = %.1f%%\n",
        100.0 * len / (f64)(buckets * 16),
        100.0 * len * sizeof(KEY) / total,
        100.0 - 100.0 * len * (sizeof(KEY) + sizeof(VALUE)) / total
    ));

    isize stats[17] = {};

    for (isize i = 0; i < buckets; i++) {
        HashMap(Bucket) *bucket = &map.table->buckets[i];
        i8 used   = 0;
        i8 marked = 0;
        for (i8 j = 0; j < 16; j++) {
            if (bucket->control[j] == 0) {
            } else if (bucket->control[j] == 1) {
                marked++;
            } else {
                used++;
            }
        }
        stats[used]++;

        if (buckets < 100) {
            if (i == 0) {
                TRY(FPrintf(w, "BUCKET USED MARK FREE  CONTROL\n"));
            }
            TRY(FPrintf(w, "%-6zd %-4d %-4d %-4d  ", i, used, marked, used)); 
            Str eol = S("\n");
            for (i8 j = 0; j < 16; j++) {
                TRY(FPrintf(w, "%02x", bucket->control[j]));
                if (j % 4 == 3) {
                    TRY(FPutLit(" ", w));
                }
                for (i8 k = 0; k < j; k++) {
                    if (bucket->control[k] == 0) {
                        continue;
                    }
                    if (bucket->control[j] == bucket->control[k]) {
                        eol = S("hit!\n");
                    }
                }
            }
            TRY(FPuts(eol, w));
        }
    }

    static const Str progress[] = { 
        S(" "),
        S("▁"), S("▂"), S("▃"), S("▄"),
        S("▅"), S("▆"), S("▇"), S("█")
    };

    f64 logStats[17] = {}, maxStat = 0;
    for (i8 i = 0; i <= 16; i++) {
        logStats[i] = log(stats[i] + 1) / log(2);
        maxStat = MAX(maxStat, logStats[i]);
    }

    for (i32 i = ceil(maxStat); i >= 0; i--) {
        TRY(FPrintf(w, "%8zu ", (usize)1 << (usize)i));
        i32 minP = ARRAY_LEN(progress) - 1;
        for (i8 j = 0; j <= 16; j++) {
            i32 p = (ARRAY_LEN(progress) - 1) * CLAMP(logStats[j] - i, 0.0, 1.0);
            minP = MIN(minP, p);
            TRY(FPuts(progress[p], w));
            TRY(FPuts(progress[p], w));
            TRY(FPuts(progress[p], w));
        }
        TRY(FPrintf(w, "\n"));
        if (minP >= ARRAY_LEN(progress) - 1) {
            break;
        }
    }

    TRY(FPrintf(w, "%8s ", S("")));
    for (i8 i = 0; i <= 16; i++) {
        TRY(FPrintf(w, "%3d", i));
    }
    TRY(FPrintf(w, "\n                      BUCKET SIZE DISTRIBUTION\n"));

    return NoError;
}

static void HashMap(LimitExceeded)(NAME map) {
    DECL_BUF_WRITER(buf, StdErr, 512);
    FREE(HashMap(PrintStats)(map, buf));

    Panicf("bucket limit is hit");
}

#undef KEY
#undef VALUE
#undef NAME
#undef HashMap
#undef HashMapPrefix

// vim: ft=c
