// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/arena.h"
#include "core/fmt.h"
#include "core/freer.h"
#include "core/simd.h"
#include "core/strbuf.h"

#include "richtext/rich.h"
#include "unilex/source_error.h"

typedef struct VM VM;

// All values are stored in the Value type and they are exactly 128 bits long.
// Often Value is big enough to fully keep an information about what type is
// stored as well the value itself, e.g. if it's an integer number, it is stored
// as a 64 bit thing in the Value. The Value type can be stored on stack,
// in registers, can be moved around and passed as a value paramater to
// functions.
//
// Stuff that doesn't fit in a single Value is kept in a Stored object in heap.
// In this case, Value stores a pointer to a Stored object along with
// its type ID and possibly some extra information.
#define ValueSize ((isize)16)
typedef union Value Value;

// Every Value starts with a borrow bit and 3 bit tag. Apparently, 128 bit is
// still quite tight to implement lists for a 64 bit system, hence all this
// bit trickery.
#define ValueTagBits 3
#define ValueHdrBits (1 + ValueTagBits) // 1 for a borrow bit
typedef enum ValueTag : u8 {
    // VTPlain is used for simple data types such as numbers. Values of those
    // types can be copied/modified with no book keeping; they can't be
    // referenced and therefore they don't have reference counter.
    VTPlain = 0b000,

    // VTIStr can host only a single type: a string of up to 15 bytes that is
    // stored inline directly in Value: Value is 16 bytes, the first byte is
    // used for this tag, the rest 15 bytes can store a small string.
    //
    // Semantically it behaves the same as Plain, there is no book keeping when
    // values of this type are copied.
    VTIStr = 0b001,

    // VTIface allows to wrap any interface in a Value. Please ensure that
    // object lifetime is longer than Value's lifetime.
    VTIface = 0b010,

    // VTRef is used to reference a VTStored value or some portion of it. When
    // a reference is created or deleted, a reference counter in the referenced
    // Stored should be updated.
    VTRef = 0b100,

    // Tight references are a special kind of references to enable relatively
    // big strings and lists.

    // VTList is a reference to a SArray. References should point to the first
    // array header for refcounting purposes, hence to store a list one needs
    // to know [begin, end] offsets to reference only a part of the array.
    //
    // A usual VTRef Value has only 4 bytes of free space (4 bytes for type and
    // 8 for the pointer), which gives only 2 bytes for each offset and
    // limits the maximal size of the array to 64k entries.
    //
    // Instead, VTList manages to provide 8 bytes for offsets, 4 bytes for
    // each, so up 4 billion elements in one array.
    VTList = 0b101,

    // VTStr is a reference to a VTStored string data. It's the same story as
    // VTList: without a dedicated tag, strings would be limited by 64KB,
    // with a dedicated tag strings up to 4GB long.
    VTStr = 0b110,

    VTTable = 0b111,
} ValueTag;
static_assert((VTPlain & 0b11) == (VTRef & 0b11)); // to make VType() fast

// StoredTag defines how to free a Stored object
#define StoredTagBits 2
typedef enum : u8 {
    STPlain  = 0b00, // no pointers inside, just free the object
    STNormal = 0b01, // pointers are in [refsAfter, used] range
    STDTor   = 0b10, // call the destructor
    STCircle = 0b11, // this structure might contain circles
} StoredTag;

// ValueType defines exactly what type is stored in this value. It's a 24 bit ID.
typedef enum ValueType {
    // special types
    VNull    = 0,
    VIStr    = VTIStr,
    VList    = VTList,
    VStr     = VTStr,
    VTable   = VTTable,

    // all the other types
    VBool = 16,
    VInt,
    VFloat,
    VIntRange,
    VTime,
    VDuration,
    VXStr,

    VOrderedMap,
    VHashMap,
    VRow,
    VRecordType,
    VRecord,

    VAccessor,
    VIndexAccessor,
    VIndexIntAccessor,
    VSliceAccessor,
    VFieldAccessor,
    VFormatAccessor,
    VReFormatAccessor,

    VIP,   // IPv4 is VTPlain, IPv6 is VTRef
    VIPNet,

    VVersion,

    VError,
    VStaticError,

    VFD,
    VPipe,
    VSink,
    VSource,
    VCoProc,
    VDir,
    VWrapCmd,
    VClosure,
    VHeapFrame,

    // runtime stuff
    VSavedFrame,
    VSavedSelector,
    VExpand,
    VEnd,

    VBuiltinLocation,
    VSourceRange,

    VBadType // not a real type, must be the last one, used as a trap
} ValueType;

typedef union {
    u32 fullType;
    struct {
        ValueTag  tag    : ValueTagBits;  // 3
        bool      borrow : 1;
        StoredTag stag   : StoredTagBits; // 2
        u8        pad    : 8 - (ValueHdrBits + StoredTagBits);
        ValueType type   : 24;
    };
} ValueTypeHdr;
static_assert(sizeof(ValueTypeHdr) == 4);

#define VTPlainHdr(typ)  ((ValueTypeHdr){ .tag = VTPlain, .type = typ })
#define VTSPlainHdr(typ) ((ValueTypeHdr){ .tag = VTRef, .stag = STPlain,  .type = typ })
#define VTNormalHdr(typ) ((ValueTypeHdr){ .tag = VTRef, .stag = STNormal, .type = typ })
#define VTDTorHdr(typ)   ((ValueTypeHdr){ .tag = VTRef, .stag = STDTor,   .type = typ })
#define VTCircleHdr(typ) ((ValueTypeHdr){ .tag = VTRef, .stag = STCircle, .type = typ })

typedef struct {
    enum : u8 {
        VIFDecimal,
        VIFBinary,
        VIFOctal,
        VIFHex,  // lowercase letters
        VIFHEX,  // uppercase letters
    } base;
    bool plus;
    u8   prefixZeroes;
} ValueIntFmt;
static_assert(sizeof(ValueIntFmt) <= 4);

typedef struct {
    bool plus : 1;
    bool hex  : 1;
    bool HEX  : 1;
    bool exp  : 1;
    bool EXP  : 1;
    u8   precision;
} ValueFloatFmt;

typedef struct { ValueTypeHdr hdr; u32 _;             bool b; u32 __;    } ValueBool;
typedef struct { ValueTypeHdr hdr; ValueIntFmt   fmt; i64  i;            } ValueInt;
typedef struct { ValueTypeHdr hdr; ValueFloatFmt fmt; f64  f;            } ValueFloat;
typedef struct { ValueTypeHdr hdr; u32 data;          SourceRange range; } ValueSourceRange;

static_assert(sizeof(ValueInt) == 16);
static_assert(sizeof(ValueFloat) == 16);

typedef struct { ValueTypeHdr hdr; u32 data; void *ptr; } ValueStaticPtr;
typedef struct { ValueTypeHdr hdr; u32 data; Str  *str; } ValueStaticStr;

#define IStrMaxLen 15
typedef union {
    struct {
        ValueTag tag : ValueTagBits;
        bool  borrow : 1;
        u8       pad : (8 - ValueTagBits - 1);
    };

    char s[ValueSize];
} ValueIStr;

typedef struct Stored Stored;

typedef struct {
    ValueTypeHdr hdr;
    union {
        u32 data;
        u16 data16[2];
    };
    Stored *ptr;
} ValueRef;

typedef struct {
    ValueTag  tag : ValueTagBits;
    bool   borrow : 1;
    uintptr_t ptr : (64 - ValueTagBits - 1);
} ValueTightPtr;

#define UnpackTightPtr(p) ((Stored *)((uintptr_t)(p).ptr << (ValueHdrBits)))
#define PackTightPtr(b, t, p) ({                    \
    Stored *__p = p;                                \
    assert(likely(0 == ((uintptr_t)__p & 0x0F)));   \
    (ValueTightPtr){                                \
        .tag = t,                                   \
        .borrow = b,                                \
        .ptr = (uintptr_t)__p >> (ValueHdrBits)     \
    };                                              \
})

typedef struct { ValueTightPtr tab;  void     *self; } ValueIface;
typedef struct { ValueTightPtr ptr;  u32 begin, end; } ValueStr;
typedef struct { ValueTightPtr ptr;  u32 begin, end; } ValueList;

typedef struct __attribute__ ((packed)) {
    ValueTightPtr ptr;
    u16 width : 16;
    u32 begin : (32 - 8);
    u32 end   : (32 - 8);
} ValueTable;

typedef union ALIGN16 Value {
    struct {
        ValueTag   tag : ValueTagBits;
        bool    borrow : 1;
        u8        pad1 : (8 - 1 - ValueTagBits);
        ValueType type : 24;
    };
    struct {
        u8 tagBorrow : ValueHdrBits;
        u8 pad2      : (8 - 1 - ValueTagBits);
    };
    ValueTypeHdr  hdr;
    ValueTightPtr tightPtr;

    u8x16 simd;
    u128 data128;
    u64  data64[2];
    u32  data32[4];
    u8   data8[16];

    ValueRef     ref;
    ValueIStr    istr;
    ValueStr     str;
    ValueList    list;
    ValueTable   table;
    ValueIface   iface;

    ValueBool    _bool;
    ValueInt     _int;
    ValueFloat   _float;

    ValueSourceRange sourceRange;

    ValueStaticPtr staticPtr;
    ValueStaticStr staticStr;
} Value, *ValuePtr;

static_assert(sizeof(Value) == ValueSize);

typedef struct ALIGN16 MemValue {
    Value v;
} MemValue, *MemValuePtr;

static always_inline ValueType VType(Value v) {
    static_assert((VTPlain & 0b11) == (VTRef & 0b11));

    return ((v.tag & 0b11) == (VTPlain & 0b11)) ? v.hdr.type : (ValueType)v.tag;
}

typedef struct {
    Value _1,  _2;
} Value2;

typedef struct {
    MemValue _1, _2;
} MemValue2;

#define STORED_MAX_SIZE (INT32_MAX - 1)

#define STORED_NORMAL_HEADER   \
    struct ALIGN16 {           \
        u32 refCounter;        \
        i32 size;              \
        i32 refsBegin;         \
        i32 refsEnd;           \
    }

#define STORED_HEADER           \
    struct {                    \
        u32 refCounter;         \
        i32 size;               \
    }

typedef struct ALIGN16 Stored {
    // refCounter tracks how many references to this object exist.
    u32 refCounter;

    // size is how many MemValues this stored has, e.g. size=5 means five
    // Values follow the header, therefore the total size is (5 + 1)*16 bytes.
    i32 size;

    union {
        /* STNormal  */ struct { i32 refsBegin, refsEnd; };
        /* otherwise */ u64 data64;
    };

    MemValue a[];
} Stored, *StoredPtr;
static_assert(sizeof(Stored) == 16);

#define PackIface(i) ({                                         \
    typeof(i) __iface = (i);                                    \
    PackIface2(__iface.tab, __iface.self);                      \
})

#define PackIface2(tab_, self_)                                 \
    ((Value){.iface = (ValueIface){                             \
        .tab = (ValueTightPtr){                                 \
            .borrow = 0,                                        \
            .tag = VTIface,                                     \
            .ptr = (uintptr_t)(tab_) >> 4,                      \
        },                                                      \
        .self = (void *)(self_)                                 \
    }})

static always_inline Interface UnpackIface(Value v) {
    if (v.tag != VTIface || !v.iface.tab.ptr) {
        return (Interface){};
    }

    return (Interface){
        .tab = (void *)(((uintptr_t)v.iface.tab.ptr) << 4),
        .self = v.iface.self
    };
}

static always_inline Interface passInterface(Interface i) {
    return i;
}
static always_inline Interface passTI(TI i) {
    return (Interface){ .tab = (void *)i.tab, .self = i.self };
}

#define MaybeUnpack(v) _Generic(v,  \
        Value:     UnpackIface,     \
        TI:        passTI,          \
        Interface: passInterface    \
    )(v)

#undef AS
#define AS(in, targetIface) SI2I(MaybeUnpack(in), targetIface)

DEFINE_SLICE(Value,    Values);
DEFINE_SLICE(MemValue, MemValues);
DEFINE_SLICE(MemValue, ExValues);
DEFINE_SLICE(Stored *, ValuesStored);

DEFINE_TUPLE2(Value, MemValuePtr);
DEFINE_TUPLE2(Value, Error);
DEFINE_TUPLE2(Value, bool);

typedef char *charPtr;
DEFINE_TUPLE2(StoredPtr, charPtr);
DEFINE_TUPLE2(MemValuePtr, Error);

TYPE_INFO_PROTO(Value);
TYPE_INFO_PROTO(Values);
TYPE_INFO_PROTO(MemValues);
TYPE_INFO_PROTO(ExValues);
TYPE_INFO_PROTO(Stored);
TYPE_INFO_PROTO(MemValue2);

Str ValueTypeName(Value v);
Error ValueFormatAsJSON(Value v, struct Format f, Writer w);
Error ValueIfaceFormat(ValueIface v, struct Format f, Writer w);

IMPLEMENT_PROTO(Formatter, ValueFormatter,       Value);
IMPLEMENT_PROTO(Formatter, ValueJSONFormatter,   Value);
IMPLEMENT_PROTO(Formatter, ValueStrRawFormatter, Value);

IMPLEMENT_PROTO(Freer, MemValueFreer, MemValue);
IMPLEMENT_PROTO(Freer, ValueFreer,    Value);

IMPLEMENT_PROTO(Freer, PlainStoredFreer,  Stored);
IMPLEMENT_PROTO(Freer, NormalStoredFreer, Stored);

IMPLEMENT_PROTO(Job, vFDCloser, Stored);

Freer MkStoredFreer(Value v);

#define NOTSET
#define ZEROED
#define CONSUME

INTERFACE(ValueIterator)
    // Iterate returns ErrStop, if it wants to stop iteration
    Error (*Iterate)(void *self, Value CONSUME v);
END_INTERFACE
INTERFACE(KeyValueIterator)
    Error (*Iterate)(void *self, Value CONSUME k, Value CONSUME v);
END_INTERFACE

typedef struct ALIGN16 {
    u8 reserved[32];
} KVIteratorSpace;

INTERFACE(KVIterator)
    bool   (*HasMore)(void *self);
    Value2 (*Next   )(void *self);
    void   (*Free   )(void *self);
END_INTERFACE
IMPLEMENT_PROTO(KVIterator, EmptyKVIterator, Empty);

typedef struct Zone Zone;
INTERFACE_PROTO(SinkImp);
INTERFACE_PROTO(SrcImp);

DEFINE_TUPLE3(SinkImp, ARCPtr, Error);
DEFINE_TUPLE3(SrcImp,  ARCPtr, Error);

typedef struct ValueTypeTab {
    Str name;
    const FreerTab *Freer; // only for DTor and Circle StoredTag; Freer receives Stored *
    const FreerTab *FreerDec; // decrement refCounter, only then call *Freer

    Error (*Format) (Value in, struct Format f, Writer w);
    Error (*Pretty) (Value in, RichBlock b);
    Error (*ToJSON) (Value in, Writer w);
    u128  (*Hash)   (Value in, u128 chain);
    bool  (*Equal)  (Value a, Value b); // of the same type
    i8    (*Compare)(Value a, Value b); // of the same type

    isize (*Len)(Value in); // for lists and maps
    Value (*In) (Value in, Value el);
    Error (*Iterate) (Value CONSUME in, ValueIterator it);
    KVIterator (*MkKVIterator)(Value CONSUME in, KVIteratorSpace *space);

    Value (*IndexTake)(Value in, isize index); // for batching

    Value (*Index)(Value CONSUME in, Value index);
    Value (*Slice)(Value CONSUME in, Value begin, Value end);

    MemValuePtr (*Append)     (Zone *z, MemValue *in, Error *err);
    MemValuePtr (*IndexUpdate)(Zone *z, MemValue *in, Value CONSUME  index, Error *err);

    Value (*IndexSet)(Zone *z, Value CONSUME in, Value index, Value CONSUME newValue);
    Value (*SliceSet)(Zone *z, Value CONSUME in, Value begin, Value end, Value CONSUME list);

    Error (*Close)(Value CONSUME in);
    T3(SinkImp, ARCPtr, Error) (*AsSink)(Value CONSUME in);
    T3(SrcImp,  ARCPtr, Error) (*AsSource)(Value CONSUME in);
} ValueTypeTab;

// ExValues represents a sequence of values, where some values
// need to be expanded, e.g.
//     1, 2, [3, 4]..., [5, 6], 7, 8
// expands into
//     1, 2, 3, 4, [5, 6], 7, 8
typedef struct {
    i32 pos, sub;
} ExIter;
ExIter ExIterBegin(ExValues ex);
ExIter ExIterLast(ExValues ex);
ExIter ExIterRBegin(ExValues ex);
ExIter ExIterRLast(ExValues ex);
i8     ExIterCmp(ExIter a, ExIter b);
bool   ExIterIsValid(ExValues ex, ExIter it);
bool   ExIterRNext(ExValues ex, ExIter *it);
bool   ExIterNext(ExValues ex, ExIter *it);
bool   ExIterPrev(ExValues ex, ExIter *it);
Value  ExIterBorrow(ExValues ex, ExIter it);
Value  ExIterTake(ExValues ex,   ExIter it);
Value  ExIterListTake(Zone *z, ExValues ex, ExIter begin, ExIter last);
Value  ExIterRListTake(Zone *z, ExValues ex, ExIter begin, ExIter last);
Value  ExIterRPop(ExValues *ex);
Value  ExIterRPeek(ExValues ex);
isize  ExValuesLen(ExValues ex);
bool   ExValuesIsEmpty(ExValues ex);

DEFINE_SLICE(ValueTypeTab, ValueTypeTabs);
extern const ValueTypeTabs BuiltinValueTypes;

static always_inline ValueTypeTab *VTypeTabByID(ValueType typ) {
    return &BuiltinValueTypes.a[ MIN(typ, (u32)VBadType) ];
}

static always_inline ValueTypeTab *VTypeTab(Value v) {
    return VTypeTabByID(VType(v));
}
static always_inline Str VTypeName(Value v) {
    return VTypeTab(v)->name;
}

static inline bool VZero(Value in) {
    in.borrow = false;
    return !in.data64[0];
}
bool VTabHasLen(const ValueTypeTab *tab);
bool VTabHasIndexUpdate(const ValueTypeTab *tab);
bool VTabHasIndexTake(const ValueTypeTab *tab);
bool VTabHasEqual(const ValueTypeTab *tab);
bool VTabHasCompare(const ValueTypeTab *tab);
bool VTabHasIterate(const ValueTypeTab *tab);
bool VTabHasMkKVIterator(const ValueTypeTab *tab);

#define MkNull     ((Value){})
#define MkBool(v)  ((Value){ ._bool  = {{ .tag = VTPlain, .type = VBool },  .b = (v) }})
#define MkInt(v)   ((Value){ ._int   = {{ .tag = VTPlain, .type = VInt },   .i = (v) }})
#define MkFloat(v) ((Value){ ._float = {{ .tag = VTPlain, .type = VFloat }, .f = (v) }})

#define MkIStrLit(v) ((Value){.istr = {             \
    .s = "\1" v,                                    \
}})

#define MkEmptyList ((Value){ .list = {.ptr  = PackTightPtr(0, VTList, NULL)} })
#define MkEmptyMap  ((Value){ .tag = VTRef, .type = VOrderedMap })
#define MkEmptyStr  ((Value){ .tag = VTIStr })

static inline Value MkBuiltinLocation(const CodeLocation *cl) {
    return (Value){ .staticPtr = {
        .hdr = VTPlainHdr(VBuiltinLocation),
        .ptr = (void *)cl,
    }};
}

static inline Value MkSourceRange(SourceRange range) {
    return (Value){ .sourceRange = {
        .hdr = VTPlainHdr(VSourceRange),
        .range = range,
    }};
}

static always_inline Values    M2Vs(MemValues m) { return (Values){ &m.a[0].v, m.len, m.cap }; }
static always_inline ExValues  M2Es(MemValues m) { return (ExValues){ m.a, m.len, m.cap }; }
static always_inline MemValues E2Ms(ExValues e)  { return (MemValues){ e.a, e.len, e.cap }; }
static always_inline MemValues V2Ms(Values v)    { return (MemValues){ (void *)v.a, v.len, v.cap }; }

static inline MemValues SFull(Stored *s) {
    if (!s) {
        return (MemValues){};
    }

    return (MemValues){
        .a   = s->a,
        .len = s->size,
        .cap = s->size
    };
}

static inline MemValues SUsed(Stored *s, i32 used) {
    return SUBSLICE(SFull(s), 0, used);
}

/*
 * MemValue manipulations:
 *
 *     MCopy(a, b)   <=> Release(a); a <- Reference(b)
 *     MBorrow(a, b) <=> Release(a); a <- Borrow(b)
 *     MSet(a, b)    <=> Release(a); a <- UnBorrow(b); b <- 0
 *     MMove(a, b)   <=> Release(a); a <- b; b <- 0
 *     MPlace(a, b)  <=> Release(a); a <- b
 *
 *     M*Init(a, b) are same as M*(a, b), but without Release(a).
 *     M*All(as, bs) are the same, but work for lists.
 *
 *     MClean(a)     <=> Release(a), a <- 0
 *     MWipe(a)      <=>             a <- 0
 *     MTake(a)      <=> return a,   a <- 0
 */

void MSet   (MemValue *dst, CONSUME Value  v);
void MSetAll(MemValues dst, MemValues src);
void MSetBorrow(MemValue *dst, Value v);
void MSetBorrowAll(MemValues dst, Values src);
void MCopyAll(MemValues dst, MemValues src);

#define MClean(m)    MClean_(m, CODE_LOCATION)
#define MCleanAll(m) MCleanAll_(m, CODE_LOCATION)

void MClean_   (MemValue *m, const CodeLocation *cl);
void MCleanAll_(MemValues mems, const CodeLocation *cl);

void MMoveAll(MemValues dst, MemValues src);

Value MBorrow(MemValue *m);
void  MBorrowAll(MemValues dst, MemValues src);

void SSet(Stored *s, i32 idx, CONSUME Value v);
Value MTake(MemValue *mem);

static always_inline Stored *VStored(Value v) {
    Stored *out = UnpackTightPtr(v.str.ptr);
    const ValueTag tag = v.tag;
    if (tag < VTRef) {
        out = NULL;
    } else if (tag == VTRef) {
        out = v.ref.ptr;
    }
    return out;
}

static bool VIsStr(Value v);
Str VStrRef(Value *v);

#include <pthread.h>

#define DEBUG_VALUE(v, s) (false)
#ifdef DEBUG_VALUE
#   define VSEEN(v, cl)                                                 \
        do {                                                            \
            Stored *s = VStored(v);                                     \
            if (s != NULL && (DEBUG_VALUE(v, s))) {                     \
                DECL_BUF_WRITER(buf, StdErr, 128);                      \
                FPrintf(                                                \
                    buf,                                                \
                    "%p,%d,%zs,%s,%d,%zd,%v\n",                         \
                    s, s->refCounter, __PRETTY_FUNCTION__,              \
                    VTypeName(v), s->size, (isize)pthread_self(),       \
                    MkIfaceUnqual(CodeLocationTI, cl)                   \
                );                                                      \
            }                                                           \
        } while (0)
#else
#   define VSEEN(v, cl) do {} while (0)
#endif

// VRelease cleans provided Value. If it refers some stored data, VRelease
// first decrements the refcounter and if necessary frees up the stored data
// recursively.
#define VRelease(v) VRelease_(v, CODE_LOCATION)
static always_inline void VRelease_(Value CONSUME v, const CodeLocation *cl) {
    Stored *s = v.ref.ptr;

    switch (v.tagBorrow) {
    default:
        // this is not a reference type or value is borrowed,
        // hence nothing to release
        return;

    case (u8)VTTable:
    case (u8)VTList:
    case (u8)VTStr:
        s = UnpackTightPtr(v.str.ptr);
        break;

    case (u8)VTRef:
        break;
    }

    if (!s) {
        return;
    }

    u32 refs = Atomic(sub_fetch, Release, &s->refCounter, 1);
    VSEEN(v, (CodeLocation *)cl);
    if (refs == 0) {
        void vRelease(Value CONSUME, Stored *, const CodeLocation *);
        vRelease(v, s, cl);
    }
}

static always_inline void SReleaseWithFreer(Stored *s, const FreerTab *next) {
    u32 refs = Atomic(sub_fetch, Release, &s->refCounter, 1);
    if (refs == 0) {
        next->Free(s);
    }
}

#define VReference(v) VReference_(v, CODE_LOCATION)
static always_inline Value VReference_(Value v, const CodeLocation *cl) {
    v.borrow = false;
    Stored *s = VStored(v);
    if (!s) {
        return v;
    }
    Atomic(add_fetch, Acquire, &s->refCounter, 1);
    VSEEN(v, (CodeLocation *)cl);
    return v;
}

static always_inline Value VUnBorrow(Value v) { return v.borrow ? VReference(v) : v; }

// VReadOnly says wheater you can change the given object. VReadOnly should
// only be used with references.
static inline bool VReadOnly(Value v) {
    if (v.borrow) {
        return true;
    }
    Stored *s = VStored(v);
    return s == NULL || s->refCounter > 1;
}

static inline Value VBorrow(Value v) {
    v.borrow = true;
    return v;
}

struct VCompareBy {
    Values pathes;
    bools  reverse;
    VM *vm;
};

i8 VCompare(Value a, Value b);
i8 VCompareBy(struct VCompareBy *cmp, Value a, Value b);

int VCmp(const void *a, const void *b, void *arg);
int VCmpBy(const void *a, const void *b, void *arg);

bool VEqual(Value a, Value b);
bool VEqualStr(Value a, Str b);
bool VHasPrefixStr(Value a, Str prefix);

static inline bool VIsStr(Value in) {
    ValueType vt = VType(in);
    return vt == VIStr || vt == VStr;
}

static inline bool VSupportsBatching(Value in) {
    return VTypeTab(in)->IndexTake != VTypeTab(MkNull)->IndexTake;
}

static inline bool VIsAccessor(Value in) {
    switch (VType(in)) {
    case VIndexIntAccessor:
    case VIndexAccessor:
    case VSliceAccessor:
    case VFieldAccessor:
    case VFormatAccessor:
    case VReFormatAccessor:
    case VAccessor:
        return true;
    default:
        return false;
    }
}

static inline bool VIsMap(Value in) {
    switch (VType(in)) {
    case VRecord:
    case VHashMap:
    case VOrderedMap:
        return true;
    default:
        return false;
    }
}

static inline bool VIsTrue(Value in) {
    return VType(in) == VBool && in._bool.b;
}

static inline bool VIsFalse(Value in) {
    return VType(in) == VBool && in._bool.b == false;
}

static inline bool VIsFalseOrNull(Value in) {
    return VType(in) == VNull || (VType(in) == VBool && !in._bool.b);
}

#define VTRY(expr) ({                       \
    Error _vtry_err = (expr);               \
    if (unlikely(_vtry_err.tab)) {          \
        return PackIface(_vtry_err);        \
    }                                       \
})

#define EXPECT_VTYPE(v, type) ({            \
    ValueType _vtype = VType(v);            \
    _vtype == (type) ? NoError :            \
        Errorf(                             \
            "cast",                         \
            "expected %s, but got %s",      \
            VTypeTabByID(type)->name,       \
            VTypeTabByID(_vtype)->name      \
        );                                  \
})

#define EXPECT_VSTR(v) ({                   \
    VIsStr(v) ? NoError :                   \
        Errorf(                             \
            "cast",                         \
            "expected string, but got %s",  \
            VTypeName(v)                    \
        );                                  \
})

Value MkStrCold(Zone *z, Str s);
Str VStrRef(Value *v);
Str VStrRefEx(Arena *a, Value *v);
Str VSmallStrRef(Value *v);
Str VStrToStr(Arena *a, Value v);
bool VStrEqual(Value a, Value b);
Value VStrSlice(Value CONSUME in, i32 begin, i32 end);

bool  VIsSingleLineStr(Value v); // v is str and has no \n

Error VFormat(Value in, struct Format fmt, Writer w);
Error VStrRawWrite(Value in, Writer w); // if v is str, print raw
Error VTermWrite(Value in, Writer w);   // if v is str and has no \n, print raw
Error VTermWriteln(Value in, Writer w); // + \n
Error VTermPretty(Value in, RichBlock b);
Error VStrArgWrite(Value in, Writer w); // if v is str and bareword, print raw
Error VStrArgPretty(Value in, RichBlock b);

static inline Error VPretty(Value in, RichBlock b) { return VTypeTab(in)->Pretty(in, b); }
static inline u128  VHash  (Value v,  u128 chain)  { return VTypeTab(v)->Hash(v, chain); }
static inline Error VClose(Value CONSUME v) {
    ValueTypeTab *tab = VTypeTab(v);
    if (tab->Close == NULL) {
        VRelease(v);
        return NoError;
    }
    return tab->Close(v);
}

static always_inline Value MkStr(Zone *z, Str s) {
    if (unlikely(s.len > 15)) {
        return MkStrCold(z, s);
    }

    if (s.len == 0) {
        return (Value){.tag = VTIStr};
    }

    // Strings are always 16-bytes aligned, hence strings with .len <= 15
    // occupy one or two 16-byte chunks.

    u8x16 v;
    if (((intptr_t)s.a&0xF) + s.len > 16) {
        // the string spans two 16-byte chunks, it's safe to load unaligned
        v = u8x16LoadU(s.a);
    } else {
        // the string fits inside s single 16-byte chunk
        v = u8x16Load((void *)((intptr_t)s.a &~ 0xF));
        v = u8x16ShiftRight(v, ((intptr_t)s.a & 0xF));
    }
    v = u8x16ShiftLeft(v, 1);
    v = u8x16Set(v, VTIStr, 0);
    v = u8x16And(v, u8x16LeftMask[s.len]);
    return (Value){.simd = v};
}

// MkStrFast loads `Str s` when s.len <= 15 bytes. The caller must ensure that
// addresses [s.a, s.a+16) are safe to fetch.
static always_inline Value MkStrFast(Str s) {
    u8x16 v = u8x16LoadU(s.a);             // load 16 bytes unaligned
    v = u8x16ShiftLeft(v, 1);              // create space for a header
    v = u8x16Set(v, VTIStr, 0);            // put header into 0-th byte
    v = u8x16And(v, u8x16LeftMask[s.len]); // keep header and string, zero everything else
    return (Value){.simd = v};
}

static always_inline isize VIStrLen(Value v) {
    u32 mask = u8x16EqualMask(v.simd, u8x16Zero());
    i32 out =  __builtin_ctz(mask | (1 << 16));
    return out - 1;
}

Value VBoolNullAnd(Zone *z, Value CONSUME a, Value CONSUME b);
Value VBoolNullOr(Zone *z, Value CONSUME a, Value CONSUME b);

isize VLen(Value ref);
Value VIndex    (Value CONSUME in, Value idx);
Value VIndexInt (Value CONSUME in, isize idx);
Value VIndexTake(Value in,         isize idx);
bool  VZero(Value v);
Value VSubSlice(CONSUME Value v, isize begin, isize end);

static inline Error VDump(Value v, Writer w) {
    return VTypeTab(v)->Format(v, F(), w);
}

Error ExValuesAssign(Zone *z, ZEROED ExValues dst, CONSUME ExValues src);
void  ExValuesAppend(Zone *z, Values *list, CONSUME ExValues src);

MemValuePtr VIndexUpdate(Zone *z, MemValue *in, Value CONSUME index, Error *err);
Error VIterate (Value CONSUME v, ValueIterator it);
Error VIterate2(Value CONSUME v, KeyValueIterator it);

Value MkStrFromBytes(Bytes b);
Error XStrBytesAddEscape(Bytes *b, char x);
Value MkXStrFromBytes(Bytes b);

void  InitStrBytes(Bytes b);
Value MkStrFromOffsetBytes(Bytes b, i32 begin, i32 end);
void  FinalizeStrBytes(Bytes b);

Value MkIntFromStr(Str str);
Value MkFloatFromStr(Str str);

typedef struct {
    Str name;
} TimeZone;
extern const TimeZone LocalTimeZone, UTCTimeZone;
Value MkIntRange(Zone *z, i64 begin, i64 end, i64 step);
Value MkNow(const TimeZone *tz);
Value MkDuration(duration d);

Value2 VCompoundSplitOption(Zone *z, CONSUME Value v);
Value2 VStrSplitLines(Zone *z, CONSUME Value v);

Value MkList(Zone *z, i32 len, i32 cap);
Value MkListFromValues(Values in);
Value VListAppend(Zone *z, Value list, Value v);
Values VListValues(Value list);
void VListGrow(Zone *z, MemValue *m, isize len);

Value MkMap(Zone *z, isize cap);
Value MkMapFromStr2s(Zone *z, Str2s keyValues);
Value MapKeys(Zone *z, CONSUME Value map);
Value MkHashMap(Zone *z, i32 cap);
Value MMapGet(MemValue *map, Value key);
void  MMapSet(Zone *z, MemValue *map, CONSUME Value key, CONSUME Value val);

Value MkRecordType(Zone *z, CONSUME Values fields);
Value TableIndex(CONSUME Value ref, isize idx);
T2(StoredPtr, charPtr) MkTableStored(Zone *z, CONSUME Value type, u32 cap);
Value MkTable(Stored *s, i32 pos);
Value RowIndex(CONSUME Value v, isize idx);

Value MkIdentityAccessor();
Value MkIndexIntAccessor(isize idx);
Value MkFieldAccessor(Zone *z, Str fmt);
Value MkFormatAccessor(VM *vm, Value root);
Value MkReFormatAccessor(VM *vm, Value root);

Value MkAccessorFromValues(Values prep);
Value VFollow(VM *vm, CONSUME Value in, CONSUME Value path);

// Wrap takes a function, some arguments and returns a new function. This is
// basically a function curry from functional programming.
Value MkWrapFromValues(Values in);
Value MkHeapFrame(Zone *z, i32 vars);

Str VDirRef(Value v);
Value MkCWD(Zone *z);
Value MkRootDir(Zone *z);
Value VChangeDir(Zone *z, CONSUME Value cwd, Str path);
T2(int, Error) OpenAt(Value cwd, Value name, int flags, mode_t mode);
Value VDirGlobSingle(Value cwd, Value pattern);

T2(Value, Error) FastUnJSON(Zone *z, Reader r);
