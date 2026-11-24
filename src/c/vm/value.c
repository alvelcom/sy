// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/param.h>
#include <wctype.h>
#include <unistd.h>

#include "core/buffered_io.h"
#include "core/bytes.h"
#include "core/defer.h"
#include "core/fs.h"
#include "core/hash.h"
#include "core/reflection.h"
#include "core/strbuf.h"

#include "ast/ast.h"
#include "vm/alloc.h"
#include "vm/vtype_ops.h"
#include "vm/value.h"

#define Case(c, r) case c: return r

TYPE_INFO_IFACE(ValueIterator);
TYPE_INFO_IFACE(KeyValueIterator);

Error ifaceFormat(Value in, struct Format f, Writer w) {
    Interface iface = UnpackIface(in);
    return FPrintf(w, "<interface %T>", iface);
}

Error ifacePretty(Value in, RichBlock b) {
    Interface iface = UnpackIface(in);
    return RichPrint(
        b,
        INTERNAL_STYLE, S("<interface "),
        INTERNAL_STYLE, F(.verb='T'), iface,
        INTERNAL_STYLE, S(">")
    );
}

Error ValueFormatAsJSON(Value v, struct Format fmt, Writer w) {
    return VTypeTab(v)->ToJSON(v, w);
}

static Error valueFormat(void *self, struct Format fmt, Writer w) {
    Value v = *(Value *)self;
    return VTypeTab(v)->Format(v, fmt, w);
}
static Error valueFormatAsJSON(void *self, struct Format fmt, Writer w) {
    assert(self);
    return ValueFormatAsJSON(*(Value *)self, fmt, w);
}

TYPE_INFO(Stored);
TYPE_INFO(Value,    .Format = valueFormat);
TYPE_INFO(MemValue, .Format = valueFormatAsJSON);
TYPE_INFO_SLICE(Value, Values);
TYPE_INFO_SLICE(MemValue, MemValues);
TYPE_INFO_SLICE(MemValue, ExValues);
TYPE_INFO_FIELDS(MemValue2)
    TIFIELD(MemValue2, _1, &MemValueTI),
    TIFIELD(MemValue2, _2, &MemValueTI),
END_TYPE_INFO_FIELDS

IMPLEMENT(Formatter, Value)
    .Format = valueFormat,
END_IMPLEMENT

IMPLEMENT_CUSTOM(Formatter, ValueJSONFormatter, Value)
    .selfTI = &ValueTI,
    .Format = valueFormatAsJSON,
END_IMPLEMENT

//
// Ref counter stuff
//
StoredTag VStoredTag(Value v) {
    switch (v.tag) {
    case VTRef:
        return v.hdr.stag;

    case VTStr:
        return STPlain;

    case VTList:
    case VTTable:
        return STNormal;

    default:
        Panicf("can't release a non reference type %s", VTypeTab(v)->name);
    }
}

void vRelease(Value CONSUME v, Stored *s, const CodeLocation *cl) {
    switch (VStoredTag(v)) {
    case STNormal:
        for (u32 i = s->refsBegin; i < s->refsEnd; i++) {
            VRelease_(s->a[i].v, cl);
        }

    case STPlain:
        ZFree(s);
        return;

    case STDTor:
    case STCircle:
        const FreerTab *dtor = VTypeTab(v)->Freer;
        assert(dtor);
        dtor->Free(s);
        return;
    }
}

static void sNormalRelease(void *self) {
    Stored *s = self;
    if (!s) {
        return;
    }

    for (u32 i = s->refsBegin; i < s->refsEnd; i++) {
        VRelease(s->a[i].v);
    }
    ZFree(s);
}

static void sPlainRelease(void *s) { ZFree(s); }
IMPLEMENT_CUSTOM(Freer, PlainStoredFreer, Stored)
    .Free = sPlainRelease,
END_IMPLEMENT
IMPLEMENT_CUSTOM(Freer, NormalStoredFreer, Stored)
    .Free = sNormalRelease,
END_IMPLEMENT

static void mClean(void *m) { if (m) MClean(m); }
IMPLEMENT(Freer, MemValue)
    .Free = mClean,
END_IMPLEMENT

static void valueFree(void *v) { if (v) VRelease(*(Value *)v); }
IMPLEMENT(Freer, Value)
    .Free = valueFree,
END_IMPLEMENT

Freer MkStoredFreer(Value v) {
    Stored *s = VStored(v);
    if (!s) {
        return (Freer){};
    }

    switch (VStoredTag(v)) {
    case STPlain:
        return MkIface(PlainStoredFreer, s);

    case STNormal:
        return MkIface(NormalStoredFreer, s);

    case STDTor:
    case STCircle:
        const FreerTab *ft = VTypeTab(v)->Freer;
        assert(ft);
        return (Freer){ ft, s };
    }
    Panicf("invalid stored tag value: %x", VStoredTag(v));
}

MemValue MReference(MemValue *mem) {
    assert(mem);
    return (MemValue){ VReference(mem->v) };
}

void MRelease(MemValue *mem)   { assert(mem); VRelease(mem->v); }
Value MTake(MemValue *mem)     { Value out = mem->v; mem->v = MkNull; return out; }
Value MBorrow(MemValue *mem)   { return VBorrow(mem->v); }

void MClean_(MemValue *mem, const CodeLocation *cl) {
    assert(mem);
    VRelease_(mem->v, cl);
    mem->v = MkNull;
}
void MCleanAll_(MemValues mems, const CodeLocation *cl) {
    for (i32 i = 0; i < mems.len; i++) {
        MClean_(&mems.a[i], cl);
    }
}

inline void MSet(MemValue *dst, CONSUME Value v) {
    assert(dst);
    if (v.borrow) {
        v = VReference(v);
    }
    VRelease(dst->v);
    dst->v = v;
}

inline void SSet(Stored *s, i32 idx, CONSUME Value v) {
    assert(s);
    assert(idx >= 0);
    assert(idx < s->size);
    MSet(&s->a[idx], v);
}

// MCopyAll copies src to dst and bumps refcounters along the way.
void MCopyAll(MemValues dst, MemValues src) {
    if (src.len == 0) {
        return;
    }
    assert(src.len <= dst.len);
    assert(dst.a);
    assert(src.a);

    for (i32 i = 0; i < src.len; i++) {
        MSet(&dst.a[i], VReference(src.a[i].v));
    }
}

void MSetAll(MemValues dst, MemValues src) {
    if (src.len == 0) {
        return;
    }
    assert(src.len <= dst.len);
    assert(dst.a);
    assert(src.a);

    for (i32 i = 0; i < src.len; i++) {
        MSet(&dst.a[i], src.a[i].v);
        src.a[i] = (MemValue){};
    }

}

void MZeroAll(MemValues dst) {
    if (dst.len) {
        memset(dst.a, 0, dst.len * ValueSize);
    }
}

void MBorrowAll(MemValues dst, MemValues src) {
    assert(src.len <= dst.len);
    assert(dst.a);
    assert(src.a);
    memmove(dst.a, src.a, src.len * ValueSize);
    for (i32 i = 0; i < src.len; i++) {
        dst.a[i].v.borrow = true;
    }
}

void MMoveAll(MemValues dst, MemValues src) {
    if (src.len == 0) {
        return;
    }
    if (unlikely(src.len > dst.len)) {
        Panicf("MMoveAll: src length %d is bigger than dst length %d", src.len, dst.len);
    }
    assert(dst.a);
    assert(src.a);
    for (i32 i = 0; i < src.len; i++) {
        MRelease(&dst.a[i]);
    }
    memmove(dst.a, src.a, src.len * ValueSize);
    memset(src.a, 0, src.len * ValueSize);
}

void MPlaceAll(MemValues dst, CONSUME Values src) {
    if (src.len == 0) {
        return;
    }
    assert(src.len <= dst.len);
    assert(dst.a);
    assert(src.a);
    memmove(dst.a, src.a, src.len * ValueSize);
}

void MCopyOrMove(bool copy, MemValues dst, MemValues src) {
    if (copy) {
        MCopyAll(dst, src);
    } else {
        MMoveAll(dst, src);
    }
}

bool VEqual(Value a, Value b) {
    a.borrow = true;
    b.borrow = true;

    ValueType typeA = VType(a);
    ValueType typeB = VType(b);
    if (typeA == typeB) {
        const ValueTypeTab *tab = VTypeTab(a);
        if (!VTabHasEqual(tab) && VTabHasCompare(tab)) {
            return tab->Compare(a, b) == 0;
        } 
        return tab->Equal(a, b);
    }

    BinOperation bin = LookupBinOperaton(OEq, typeA, typeB);
    if (bin) {
        Value result = bin(NULL, a, b);
        if (unlikely(VType(result) != VBool)) {
            Panicf(
                "custom binary operator '==' for type %q and %q returned %q, however %q is expected",
                VTypeName(a), VTypeName(b), VTypeName(result), VTypeName(MkBool(true))
            );
        }
        return result._bool.b;
    }

    return false;
}

i8 VStrCompare(Value a, Value b) {
    Arena tmp = {};
    char buf[512];
    ArenaAddSpan(&tmp, buf, sizeof(buf));
    defer { FreeArena(&tmp); };

    Str left = VStrRef(&a), right = VStrRef(&b);
    if (left.len == -1) {
        left = VStrToStr(&tmp, a);
    }
    if (right.len == -1) {
        right = VStrToStr(&tmp, b);
    }
    return StrCompare(left, right);
}

bool VStrEqual(Value a, Value b) {
    return VStrCompare(a, b) == 0;
}

Value VStrEq(Zone *z, Value CONSUME a, Value CONSUME b) {
    defer { VRelease(a); VRelease(b); }

    return MkBool(VStrEqual(a, b));
}

Value VStrNEq(Zone *z, Value CONSUME a, Value CONSUME b) {
    defer { VRelease(a); VRelease(b); }

    return MkBool(!VStrEqual(a, b));
}

bool vIStrEqual(Value a, Value b) {
    return (a.data64[0] == b.data64[0]) & (a.data64[1] == b.data64[1]);
}
Value vIStrEq(Zone *, Value CONSUME a, Value CONSUME b) {
    return MkBool(vIStrEqual(a, b));
}

Value vStrAdd(Zone *zone, Value CONSUME a, Value CONSUME b) {
    Bytes ba = StrToBytes(VStrRef(&a));
    Bytes bb = StrToBytes(VStrRef(&b));
    isize target = ba.len + bb.len;

    Stored *sa = VStored(a);
    Stored *sb = VStored(b);
    if (sa != sb) {
        if (!a.borrow
            && sa != NULL
            && sa->refCounter == 1
            && sa->size*ValueSize >= target
        ) {
            char *space = (void *)sa->a;
            memmove(space,          ba.a, ba.len);
            memmove(space + ba.len, bb.a, bb.len);
            VRelease(b);
            return (Value){.str = {
                .ptr   = PackTightPtr(0, VTStr, sa),
                .begin = 0,
                .end   = target,
            }};
        }
        if (!b.borrow
            && sb != NULL
            && sb->refCounter == 1
            && sb->size*ValueSize >= target
        ) {
            char *space = (void *)sb->a;
            memmove(space + ba.len, bb.a, bb.len);
            memmove(space,          ba.a, ba.len);
            VRelease(a);
            return (Value){.str = {
                .ptr   = PackTightPtr(0, VTStr, sb),
                .begin = 0,
                .end   = target,
            }};
        }
    }

    defer { VRelease(a); VRelease(b); }
    if (target <= IStrMaxLen) {
        Bytes out = LOCAL(Bytes, ValueSize);
        FixedBytesWriter.Write(&out, ba);
        FixedBytesWriter.Write(&out, bb);
        return MkStr(NULL, BytesToStr(out));
    } else {
        Bytes out = ZBytes(zone, target);
        BytesWrite(&out, ba);
        BytesWrite(&out, bb);
        return MkStrFromBytes(out);
    }
}

Error vStrAddMut(Zone *zone, MemValue *m, Value CONSUME b) {
    m->v = vStrAdd(zone, MTake(m), b);
    return NoError;
}

i8 VCompare(Value a, Value b) {
    i32 diff = (i32)VType(a) - (i32)VType(b);
    if (diff != 0) {
        return CLAMP(diff, -1, 1);
    }

    return VTypeTab(a)->Compare(a, b);
}

i8 VCompareBy(struct VCompareBy *cmp, Value a, Value b) {
    a = VBorrow(a);
    b = VBorrow(b);

    for (i32 i = 0; i < cmp->pathes.len; i++) {
        Value path = VBorrow(cmp->pathes.a[i]);
        Value va = VFollow(cmp->vm, a, path);
        Value vb = VFollow(cmp->vm, b, path);
        defer { VRelease(va); VRelease(vb); }

        Error errA = AS(va, Error);
        Error errB = AS(vb, Error);
        if (errA.tab || errB.tab) {
            i8 res = CMP((i8)!!errA.tab, (i8)!!errB.tab);
            FREE(errA);
            FREE(errB);
            return res;
        }

        i8 res = VCompare(va, vb);
        if (res == 0) {
            continue;
        }
        if (i < cmp->reverse.len && cmp->reverse.a[i]) {
            res = -res;
        }
        return res;
    }
    return 0;
}

int VCmp(const void *a, const void *b, void *arg) {
    return VCompare(*(Value *)a, *(Value *)b);
}
int VCmpBy(const void *a, const void *b, void *arg) {
    return VCompareBy(arg, *(Value *)a, *(Value *)b);
}

Str VStrToStr(Arena *a, Value v) {
    Arena tmp = {};
    char buf[512];
    ArenaAddSpan(&tmp, buf, sizeof(buf));
    defer { FreeArena(&tmp); };
    StrBufChain chain = { .arena = &tmp };

    Error err = VTypeTab(v)->Format(v, F(), MkIface(StrBufChainWriter, &chain));
    if (err.tab) {
        PANICF("%w", err);
    }

    return StrBufChainToStr(a, &chain);
}

static always_inline Str vIStrRef(Value *v) {
    return (Str){ v->istr.s + 1, VIStrLen(*v) };
}

Str VStrRef(Value *v) {
    if (likely(v->tag == VTIStr)) {
        return vIStrRef(v);
    } else if (likely(v->tag == VTStr)) {
        Stored *stored = UnpackTightPtr(v->str.ptr);
        return (Str){(char *)stored->a + v->str.begin, v->str.end - v->str.begin};
    }
    return (Str){ 0, -1 };
}

Str VStrRefEx(Arena *a, Value *v) {
    Str out = VStrRef(v);
    if (out.len >= 0) {
        return out;
    }
    return VStrToStr(a, *v);
}

Str VSmallStrRef(Value *v) {
    u32 mask = u8x16EqualMask(v->simd, u8x16Zero());
    u32 len = __builtin_ctz((mask >> 4) | (1 << 12));
    return (Str){ (void *)&v->data8[4], len };
}

// jsonNeedEscapeKernel checks whether any char is < 32, equals '"' or is a
// backslash
static always_inline u8x16 jsonNeedEscapeKernel(u8x16 in) {
    u8x16 reg = u8x16Equal(u8x16SubSat(in, u8x16Init(31)), u8x16Zero());
    reg = u8x16Or(reg, u8x16Equal(in, u8x16Init(0x22))); // '"'
    reg = u8x16Or(reg, u8x16Equal(in, u8x16Init(0x5c))); // '\'
    return reg;
}

static always_inline bool strApplyKernel(Value str, u8x16 kernel(u8x16 in)) {
    assert(str.tag == VTStr);

    Str space = { (char *)&UnpackTightPtr(str.str.ptr)->a, str.str.end };

    assert(str.str.end - str.str.begin >= 0x10);

    u32 i = str.str.begin;
    u32 left = i & (u32)0xF;
    i &= ~(u32)0xF;
    if (left) {
        if (!u8x16IsZero(u8x16And(
            kernel(u8x16Load(&space.a[i])),
            u8x16RightMask[left - 1]
        ))) {
            return true;
        }
        i += 0x10;
    }
    for (; i + 16 <= space.len; i += 16) {
        if (!u8x16IsZero(kernel(u8x16Load(&space.a[i])))) {
            return true;
        }
    }

    u32 right = space.len - i;
    if (right == 0) {
        return true;
    }

    return !u8x16IsZero(u8x16And(
        kernel(u8x16Load(&space.a[i])),
        u8x16LeftMask[right - 1]
    ));
}

static always_inline bool iStrJSONNeedEscape(register Value v) {
    v.istr.s[0] = 0;
    u8x16 in = v.simd;

    u8x16 reg = jsonNeedEscapeKernel(v.simd);
    u8x16 mask = u8x16Equal(in, u8x16Zero());
    return !u8x16IsZero(u8x16AndNot(reg, mask));
}

static bool shouldEscapeChar(u8 c) {
    return c < 0x20 || c == '"' || c == '\\';
}

Value vStrIn(Value container, Value element) {
   if (!VIsStr(element)) {
       return PackIface(Errorf(
           "cast", "expected string, got %s",
           VTypeName(element)
       ));
   }

   Str haystack = VStrRef(&container);
   Str needle = VStrRef(&element);
   return MkBool(-1 != StrIndex(haystack, needle));
}

Error VStrPretty(Value in, RichBlock b) {
    TRY(RichPrint(b, "\""));

    Str s = VStrRef(&in);
    for (isize begin = 0; begin < s.len; ) {
        isize end = begin;
        for (; end < s.len && !shouldEscapeChar(s.a[end]); end++);

        if (begin != end) {
            TRY(RichPrint(b, STR_STYLE, NO_BREAK, SUBSLICE(s, begin, end)));
            begin = end;
        }
        if (end < s.len) {
            unsigned char c = s.a[end];
            Str replace = {};
            switch (c) {
            case '"':  replace = S("\\\""); break;
            case '\\': replace = S("\\\\"); break;
            case '\n': replace = S("\\n");  break;
            case '\r': replace = S("\\r");  break;
            case '\t': replace = S("\\t");  break;
            case '\e': replace = S("\\e");  break;
            case '\b': replace = S("\\b");  break;
            }
            if (replace.len) {
                TRY(RichPrint(b, NO_BREAK, replace));
            } else {
                TRY(RichPrint(b, NO_BREAK, "\\x", F(.verb='x', .zero=true, .width=2), (i32)c));
            }
            begin++;
        }
    }

    return RichPrint(b, NO_BREAK, "\"");
}

Error VStrFormat(Value in, struct Format fmt, Writer w) {
    Str s = VStrRef(&in);
    fmt.verb = 'q';
    return FormatStr(w, fmt, s);
}

Error VIStrToJSON(register Value in, Writer w) {
    Bytes empty = SLICE_UNUSED(*w.self);
    bool needEscape = iStrJSONNeedEscape(in);

    if (unlikely(needEscape)) {
        Value tmp = in;
        return UNTIL_ERROR(
            FPutLit("\"", w),
            EscapeBytes(StrToBytes(vIStrRef(&tmp)), w),
            FPutLit("\"", w)
        );
    }

    if (likely(1 + 15 + 1 <= empty.len)) {
        isize len = VIStrLen(in);
        u8x16StoreU(empty.a, in.simd);
        empty.a[0] = '"';
        empty.a[len + 1] = '"';
        w.self->len += len + 2;
        return NoError;
    } else {
        Value tmp = in;
        return UNTIL_ERROR(
            FPutLit("\"", w),
            FPuts(vIStrRef(&tmp), w),
            FPutLit("\"", w)
        );
    }
}

Error VStrToJSON(Value in, Writer w) {
    Bytes empty = SLICE_UNUSED(*w.self);
    Str s = VStrRef(&in);
    if (s.len + 2 <= empty.len && !strApplyKernel(in, jsonNeedEscapeKernel)) {
        empty.a[0] = '"';
        empty.a[s.len + 1] = '"';
        if (s.len) {
            memcpy(empty.a + 1, s.a, s.len);
        }
        w.self->len += s.len + 2;
        return NoError;
    }

    return UNTIL_ERROR(
        FPutLit("\"", w),
        EscapeBytes(StrToBytes(s), w),
        FPutLit("\"", w)
    );
}

bool  VIsSingleLineStr(Value v) {
    if (VIsStr(v)) {
        Str s = VStrRef(&v);
        if (StrIndexByte(s, '\n') < 0) {
            return true;
        }
    }
    return false;
}

Error VStrRawWrite(Value in, Writer w) {
    if (VIsStr(in)) {
        Str ref = VStrRef(&in);
        return FPuts(ref, w);
    }

    return VTypeTab(in)->Format(in, F(), w);
}

Error VTermWrite(Value in, Writer w) {
    if (VIsSingleLineStr(in)) {
        Str s = VStrRef(&in);
        return FPuts(s, w);
    }
    return VTypeTab(in)->Format(in, F(), w);
}

Error VTermPretty(Value in, RichBlock b) {
    if (VIsSingleLineStr(in)) {
        Str s = VStrRef(&in);
        return RichPrint(b, NO_BREAK, s, S("\n"));
    }
    return UNTIL_ERROR(
        VTypeTab(in)->Pretty(in, b),
        RichPrint(b, S("\n"))
    );
}

static bool isPlainArg(Str in) {
    if (in.len == 0) {
        return false;
    }

    if (StrEqual(in, S("true"))
        || StrEqual(in, S("false"))
        || StrEqual(in, S("null"))
    ) {
        return false;
    }

    isize pos = 0;
    rune r = StrNextRune(in, &pos);
    if (r == '-' && pos < in.len) {
        r = StrNextRune(in, &pos);
    }
    if (iswdigit(r)) {
        return false;
    }

    for (;;) {
        if (iswspace(r)) {
            return false;
        }
        switch (r) {
        case '"': case '\'':
        case L'«': case L'»':
        case '~': case '$': case '#':
        case '(': case '{': case '[':
        case ')': case '}': case ']':
            return false;
        }

        if (pos >= in.len) {
            break;
        }
        r = StrNextRune(in, &pos);
    }

    return true;
}

Error VStrArgWrite(Value in, Writer w) {
    if (VIsStr(in)) {
        Str s = VStrRef(&in);
        if (isPlainArg(s)) {
            return FPuts(s, w);
        }
    }
    if (!VTypeTab(in)->Format) {
        Panicf("%s(%d)->Format is not defined", VTypeName(in), VType(in));
    }

    return VTypeTab(in)->Format(in, F(), w);
}

Error VStrArgPretty(Value in, RichBlock b) {
    if (VIsStr(in)) {
        Str s = VStrRef(&in);
        if (isPlainArg(s)) {
            return ICALL(b, RichText->Text, (TextStyle){}, s);
        }
    }
    return VTypeTab(in)->Pretty(in, b);
}

bool VEqualStr(Value a, Str b) {
    return StrEqual(VStrRef(&a), b);
}

bool VHasPrefixStr(Value a, Str prefix) {
    return StrHasPrefix(VStrRef(&a), prefix);
}

// SGrow allocates a new stored object and moves data over there. It's mainly
// used for linear structures to enable ammortized O(1) appends, but one can
// also use this function to shrink a stored object, if newSize is smaller than
// used data.
Stored *SGrow(Zone *z, ValueType vt, Stored *ptr, i32 used, i32 newSize) {
    assert(ptr);

    Stored *new = ZAllocNoZero(z, vt, newSize);
    MMoveAll(SFull(new), SUBSLICE(SFull(ptr), 0, used));
    new->refsBegin = ptr->refsBegin;
    new->refsEnd = ptr->refsEnd;
    sNormalRelease(ptr);

    return new;
}


isize VLen(Value in) {
    return VTypeTab(in)->Len(in);
}

Error VFormat(Value in, struct Format fmt, Writer w) {
    return VTypeTab(in)->Format(in, fmt, w);
}

Value VIndexTake(Value in, isize idx) {
    return VTypeTab(in)->IndexTake(in, idx);
}

Value VIndex(CONSUME Value in, Value idx) {
    return VTypeTab(in)->Index(in, idx);
}

Value VIndexInt(CONSUME Value in, isize idx) {
    return VTypeTab(in)->Index(in, MkInt(idx));
}

/* Value VField(CONSUME Value in, Str field, u64 hash) { */
/*     return VTypeTab(in)->Field(in, field, hash); */
/* } */

Value VSubSlice(CONSUME Value in, isize begin, isize end) {
    return VTypeTab(in)->Slice(in, MkInt(begin), MkInt(end));
}

MemValuePtr VIndexUpdate(Zone *z, MemValue *in, Value CONSUME index, Error *err) {
    return VTypeTab(in->v)->IndexUpdate(z, in, index, err);
}

Error VIterate(Value CONSUME in, ValueIterator it) {
    return VTypeTab(in)->Iterate(in, it);
}

Error VIterate2(Value CONSUME in, KeyValueIterator it) {
    return VTypeTab(in)->Iterate2(in, it);
}

/*
 * VNull
 */
u64   vNullHash(Value in)             { return 0; }
isize vNullLen(Value in)              { return 0; }
Error vNullToJSON(Value in, Writer w) { return FPutLit("null", w); }

Error vNullFormat(Value in, struct Format, Writer w) {
    return FPutLit("null", w);
}

Error vNullPretty(Value in, RichBlock b) {
    return RichPrint(b, NULL_STYLE, "null");
}

MemValuePtr vNullAppend(Zone *z, MemValue *in, Error *err) {
    in->v = MkList(z, 1, 1);
    return VIndexUpdate(z, in, MkInt(0), err);
}


Error vNullIterate(Value CONSUME ref, ValueIterator it) {
    return NoError;
}
Error vNullIterate2(Value CONSUME ref, KeyValueIterator it) {
    return NoError;
}

/*
 * Strings
 */
u128 VStrHash(Value v, u128 chain) {
    Str s = VStrRef(&v);
    return Hash(StrToBytes(s), chain);
}

Value MkStrCold(Zone *z, Str str) {
    isize size = (str.len + ValueSize - 1) / ValueSize;
    Stored *store = ZAllocNoZero(z, VStr, MUST(_ <= INT32_MAX, size));
    memcpy(store->a, str.a, str.len);
    ZZeroTail(store, (char *)store->a + str.len);

    return (Value){.str = {
        .ptr = PackTightPtr(0, VTStr, store),
        .begin = 0,
        .end = str.len,
    }};
}

Value MkStrFromStrBuf(StrBuf sb) {
    if ((sb.len - ValueSize) <= IStrMaxLen) {
        Str s = StrSlice(StrBufToStr(sb), ValueSize, sb.len);
        Value out = MkStr(NULL, s);
        free(sb.a);
        return out;
    }

    assert(sb.cap % (2*ValueSize) == 0);
    assert(((intptr_t)sb.a & 0xF) == 0);

    Stored *s = (void *)sb.a;
    *s = (Stored){
        .refCounter = 1,
        .size = sb.cap/ValueSize - 1,
    };
    return (Value){.str={
        .ptr   = PackTightPtr(0, VTStr, s),
        .begin = 0,
        .end   = sb.len - ValueSize,
    }};
}

/*
 * InitStrBytes, FinalizeStrBytes, MkStrFromOffsetBytes are the functions useful
 * for string building/buffering: one can allocate a big Bytes, put string data
 * there and turn it into many small strings.
 *
 * All 3 functions should be called from a single thread. Newly created strings
 * should not be used from other threads until FinalizeStrBuf is called: see a
 * note about refCounting in MkStrFromOffsetBytes.
 */
void InitStrBytes(Bytes b) {
    assert(b.cap % (2*ValueSize) == 0);
    assert(((intptr_t)b.a & 0xF) == 0);

    Stored *s = (void *)b.a;
    *s = (Stored){
        .refCounter = 1,
        .size = b.cap/ValueSize - 1,
    };
}

void FinalizeStrBytes(Bytes b) {
    Stored *s = (void *)b.a;
    VRelease((Value){.str={ .ptr = PackTightPtr(0, VTStr, s) }});
}

Value MkStrFromOffsetBytes(Bytes b, i32 begin, i32 end) {
    if ((end - begin) <= IStrMaxLen) {
        return MkStr(NULL, SUBSLICE(BytesToStr(b), begin, end));
    }

    assert(b.cap % (2*ValueSize) == 0);
    assert(((intptr_t)b.a & 0xF) == 0);

    begin -= ValueSize;
    end   -= ValueSize;

    assert(0 <= begin);
    assert(begin <= end);
    assert(end <= b.len - ValueSize);

    Stored *s = (void *)b.a;

    /*
     * The returned string is not used from other threads until
     * FinalizeStrBytes is called, which means it's okay to use
     * a simple increment instead of an atomic one.
     *
     * FinalizeStrBytes then commits the final refCounter once.
     */
    s->refCounter += 1;
    return (Value){.str={
        .ptr   = PackTightPtr(0, VTStr, s),
        .begin = begin,
        .end   = end,
    }};
}

Value MkStrFromBytes(Bytes b) {
    if ((b.len - ValueSize) <= IStrMaxLen) {
        Str s = SUBSLICE(BytesToStr(b), ValueSize, b.len);
        Value out = MkStr(NULL, s);
        free(b.a);
        return out;
    }

    assert(b.cap % (2*ValueSize) == 0);
    assert(((intptr_t)b.a & 0xF) == 0);

    Stored *s = (void *)b.a;
    *s = (Stored){
        .refCounter = 1,
        .size = b.cap/ValueSize - 1,
    };
    return (Value){.str={
        .ptr   = PackTightPtr(0, VTStr, s),
        .begin = 0,
        .end   = b.len - ValueSize,
    }};
}

Value VStrSlice(Value CONSUME v, i32 begin, i32 end) {
    assert(begin <= end);

    if (likely(end - begin <= IStrMaxLen)) {
        defer { VRelease(v); }
        return MkStr(NULL, StrSlice(VStrRef(&v), begin, end));
    }

    assert(v.tag == VTStr);
    assert(end <= (v.str.end - v.str.begin));

    Value copy = VUnBorrow(v);
    copy.str.end    = v.str.begin + end;
    copy.str.begin += begin;
    return copy;
}

Value2 VCompoundSplitOption(Zone *z, CONSUME Value v) {
    switch (VType(v)) {
    default: abort();
    case VIStr: {
        Str s = VStrRef(&v);
        isize idx = StrIndexByte(s, '=');
        if (idx < 0) {
            return (Value2){v, MkNull};
        }
        return (Value2){
            MkStr(z, StrSlice(s, 0, idx)),
            MkStr(z, StrSlice(s, idx+1, s.len))
        };
    }
    case VStr: {
        Str s = VStrRef(&v);
        isize idx = StrIndexByte(s, '=');
        if (idx < 0) {
            return (Value2){v, MkNull};
        }
        Value2 out = {
            VStrSlice(VBorrow(v), 0, idx),
            VStrSlice(VBorrow(v), idx+1, s.len),
        };
        VRelease(v);
        return out;
    }
    }
}

u128 vGenericFormatHash(Value v, u128 chain) {
    Hasher hash;
    char buf[256];
    struct BufferedWriter bw = {
        .buf = { buf, 0, sizeof(buf) },
        .w = MkHashWriter(&hash, chain),
    };
    Writer w = MkIface(BufferedWriter, &bw);
    Error err = UNTIL_ERROR(
        VFormat(v, F(), w),
        ICALL(w, Flush)
    );
    assert(!err.tab);
    return HasherDigest(&hash);
}

Error vGenericStrToJSON(Value v, Writer w) {
    char buf[256];
    struct BufferedWriter bw = {
        .buf = { buf, 0, sizeof(buf) },
        .w = MkIface(EscapeWriter, &w),
    };
    return UNTIL_ERROR(
        FPutLit("\"", w),
        VFormat(v, F(), MkIface(BufferedWriter, &bw)),
        BufferedWriter.Flush(&bw),
        FPutLit("\"", w)
    );
}

/*
 * ExValues
 */

isize ExValuesLen(ExValues ex) {
    isize total = 0;
    for (i32 i = 0; i < ex.len; i++) {
        if (VType(ex.a[i].v) == VExpand) {
            i++;
            if (unlikely(i == ex.len)) {
                Panicf("ExValues end abruptly after expand marker");
            }
            total += VLen(ex.a[i].v);
        } else {
            total++;
        }
    }

    return total;
}

bool ExValuesIsEmpty(ExValues ex) {
    for (i32 i = 0; i < ex.len; i++) {
        if (VType(ex.a[i].v) != VExpand) {
            return false;
        }
        i++;
        assert(i < ex.len);
        if (VLen(ex.a[i].v) > 0) {
            return false;
        }
    }
    return true;
}

bool ExIterIsValid(ExValues ex, ExIter it) {
    return it.pos >= 0 && it.pos < ex.len;
}

static MemValue *exIterGetExpanded(ExValues ex, i32 pos) {
    if (pos < 0 || pos >= ex.len) {
        return NULL;
    }
    MemValue *cur = &IDX(ex, pos);
    if (VType(cur->v) != VExpand) {
        return NULL;
    }

    i32 next = pos + 1;
    if (unlikely(next >= ex.len)) {
        Panicf("ExValues end abruptly after expand marker");
    }
    return &IDX(ex, next);
}

static inline bool exIterNormalize(
    ExValues ex, ExIter *it, bool dir, bool subDir
) {
    for (;;) {
        if ((!dir && it->pos < 0) || (dir && it->pos >= ex.len)) {
            return false;
        }
        MemValue *exp;
        if (!dir && (exp = exIterGetExpanded(ex, it->pos - 1))) {
            it->pos--;
            it->sub = subDir ? 0 : INT32_MAX;
        } else {
            exp = exIterGetExpanded(ex, it->pos);
        }
        if (!exp) {
            it->sub = 0;
            return true;
        }

        i32 len = VLen(exp->v);
        if (it->sub == INT32_MAX) {
            it->sub = len - 1;
        }
        if (0 <= it->sub && it->sub < len) {
            return true;
        }

        it->pos += dir ? 2 : -1;
        it->sub  = subDir ? 0 : INT32_MAX;
    }
}

ExIter ExIterBegin(ExValues ex) {
    ExIter it = { 0, 0 };
    exIterNormalize(ex, &it, true, true);
    return it;
}

ExIter ExIterLast(ExValues ex) {
    ExIter it = { ex.len - 1, INT32_MAX };
    exIterNormalize(ex, &it, false, false);
    return it;
}

ExIter ExIterRBegin(ExValues ex) {
    ExIter it = { ex.len - 1, 0 };
    exIterNormalize(ex, &it, false, true);
    return it;
}

ExIter ExIterRLast(ExValues ex) {
    ExIter it = { 0, INT32_MAX };
    exIterNormalize(ex, &it, true, false);
    return it;
}

bool ExIterNext(ExValues ex, ExIter *it) {
    if (it->pos >= ex.len) {
        return false;
    }

    if (exIterGetExpanded(ex, it->pos)) {
        it->sub++;
    } else {
        it->pos++;
        it->sub = 0;
    }
    return exIterNormalize(ex, it, true, true);
}

bool ExIterRNext(ExValues ex, ExIter *it) {
    if (it->pos < 0) {
        return false;
    }

    if (exIterGetExpanded(ex, it->pos)) {
        it->sub++;
    } else {
        it->pos--;
        it->sub = 0;
    }
    return exIterNormalize(ex, it, false, true);
}

bool ExIterPrev(ExValues ex, ExIter *it) {
    if (it->pos < 0) {
        return false;
    }

    if (exIterGetExpanded(ex, it->pos)) {
        it->sub--;
    } else {
        it->pos--;
        it->sub = INT32_MAX;
    }
    return exIterNormalize(ex, it, false, false);
}

Value ExIterBorrow(ExValues ex, ExIter it) {
    MemValue *cur = &IDX(ex, it.pos);
    MemValue *exp = exIterGetExpanded(ex, it.pos);
    return !exp ? MBorrow(cur) : VIndexInt(MBorrow(exp), it.sub);
}

Value ExIterTake(ExValues ex, ExIter it) {
    MemValue *cur = &IDX(ex, it.pos);
    MemValue *exp = exIterGetExpanded(ex, it.pos);
    if (!exp) {
        return MTake(cur);
    }
    Value result = VIndexTake(exp->v, it.sub);
    cur->v._int.i++;
    if (VLen(exp->v) == cur->v._int.i) {
        MClean(exp);
    }
    return result;
}

i8 ExIterCmp(ExIter left, ExIter right) {
    if (left.pos != right.pos) {
        return CMP(left.pos, right.pos);
    }
    return CMP(left.sub, right.sub);
}

i8 ExIterRCmp(ExIter left, ExIter right) {
    if (left.pos != right.pos) {
        return -CMP(left.pos, right.pos);
    }
    return CMP(left.sub, right.sub);
}

Value ExIterListTake(Zone *z, ExValues ex, ExIter first, ExIter last) {
    if (first.pos == last.pos) {
        MemValue *exp = exIterGetExpanded(ex, first.pos);
        if (exp) {
            return VSubSlice(MTake(exp), first.sub, last.sub + 1);
        }
    }

    Values out = ZValues(z, 2);
    while (ExIterCmp(first, last) <= 0) {
        APPEND(out, ExIterTake(ex, first));
        ExIterNext(ex, &first);
    }
    return MkListFromValues(out);
}

Value ExIterRListTake(Zone *z, ExValues ex, ExIter first, ExIter last) {
    if (first.pos == last.pos) {
        MemValue *exp = exIterGetExpanded(ex, first.pos);
        if (exp) {
            return VSubSlice(MTake(exp), first.sub, last.sub + 1);
        }
    }

    Values out = ZValues(z, 2);
    while (ExIterRCmp(first, last) <= 0) {
        APPEND(out, ExIterTake(ex, first));
        ExIterRNext(ex, &first);
    }
    return MkListFromValues(out);
}

// ExValuesAssign maps one set of ExValues to another:
//     $a, ...$b, $c = [1, 2, 3]..., 4, 5
// will assign $a = 1, $b = [2, 3, 4], and $c = 5.
// `src` might have any number of expansions, including zero.
// `dst` must have at most one expansion.
Error ExValuesAssign(Zone *z, ZEROED ExValues dst, CONSUME ExValues src) {
    ExIter front = ExIterBegin(src);
    ExIter back = ExIterLast(src);

    i32 elipsis = INT32_MAX;
    for (i32 i = 0; i < dst.len; i++) {
        if (VType(dst.a[i].v) == VExpand) {
            assert(elipsis == INT32_MAX);
            elipsis = i + 1;
            assert(elipsis < dst.len);
        }
    }
    isize dstLen = ExValuesLen(dst);
    isize srcLen = ExValuesLen(src);
    if (elipsis == INT32_MAX && dstLen < srcLen) {
        MCleanAll(E2Ms(src));
        return Errorf(
            "exvalue", "too many values to assign (expected %zd, got %zd)",
            dstLen, srcLen
        );
    } else if (dstLen > srcLen) {
        MCleanAll(E2Ms(src));
        return Errorf(
            "exvalue", "too few values to assign (expected %zd, got %zd)",
            dstLen, srcLen
        );
    }

    // fill a part before elipsis
    for (
        i32 i = 0;
        i < elipsis-1 && i < dst.len && ExIterCmp(front, back) <= 0;
        i++
    ) {
        Value v = ExIterTake(src, front);
        Error err = AS(v, Error);
        if (err.tab) {
            MCleanAll(E2Ms(src));
            MCleanAll(E2Ms(dst));
            return err;
        }
        dst.a[i].v = v;

        ExIterNext(src, &front);
    }

    // fill the part after elipsis
    for (
        i32 i = dst.len - 1;
        i > elipsis && i >= 0 && ExIterCmp(front, back) <= 0;
        i--
    ) {
        Value v = ExIterTake(src, back);
        Error err = AS(v, Error);
        if (err.tab) {
            MCleanAll(E2Ms(src));
            MCleanAll(E2Ms(dst));
            return err;
        }
        dst.a[i].v = v;

        ExIterPrev(src, &back);
    }

    if (elipsis != INT32_MAX) {
        Value v = ExIterListTake(z, src, front, back);
        Error err = AS(v, Error);
        if (err.tab) {
            MCleanAll(E2Ms(src));
            MCleanAll(E2Ms(dst));
            return err;
        }
        dst.a[elipsis].v = v;
    }

    return NoError;
}

void ExValuesAppend(Zone *z, Values *list, CONSUME ExValues src) {
    for (
        ExIter it = ExIterBegin(src);
        ExIterIsValid(src, it);
        ExIterNext(src, &it)
    ) {
        Value taken = ExIterTake(src, it);
        ZVALUES_APPEND(z, *list, taken);
    }
}

Value ExIterRPeek(ExValues ex) {
    if (ex.len == 0) {
        return (Value){ .type = VEnd };
    }

    MemValue *m = exIterGetExpanded(ex, ex.len - 2);
    if (!m) {
        return MBorrow(&LAST(ex));
    }

    isize len = VLen(m->v);
    if (len == 0) {
        ex.len -= 2;
        return ExIterRPeek(ex);
    }

    return VIndex(MBorrow(m), MkInt(0));
}

Value ExIterRPop(ExValues *ex) {
    if (ex->len == 0) {
        return (Value){ .type = VEnd };
    }

    MemValue *m = exIterGetExpanded(*ex, ex->len - 2);
    if (!m) {
        Value out = MTake(&LAST(*ex));
        ex->len--;
        return out;
    }
    i64 len = VLen(m->v);
    if (len == 0) {
        MClean(m);
        ex->len -= 2;
        return ExIterRPop(ex);
    }

    Value out = VIndexTake(m->v, 0);
    m->v = VSubSlice(m->v, 1, len);
    return out;
}

//
// Wrap
//

Value MkHeapFrame(Zone *z, i32 vars) {
    Stored *s = ZAlloc(z, VHeapFrame, 2*vars);
    s->refsEnd = vars;

    return (Value){.ref = {
        .hdr = VTNormalHdr(VHeapFrame),
        .data = vars,
        .ptr = s
    }};
}


//
// Directory support
//

static Value mkDir(Zone *z, Str path) {
    assert(path.len < INT32_MAX);

    // extra 1 to have a null terminated string
    u32 size = ((u32)ValueSize-1 + (u32)path.len+1) / ValueSize;
    Stored *s = ZAlloc(z, VDir, 1 + size);
    memcpy(&s->a[0], path.a, path.len);

    Value v = (Value){.ref = {
        .hdr = VTPlainHdr(VDir),
        .data = path.len,
        .ptr = s,
    }};

    return v;
}

ZStr VDirRef(Value v) {
    assert(VType(v) == VDir);
    Stored *s = v.ref.ptr;
    return (ZStr){ (void *)&s->a[0], v.ref.data };
}

Value MkCWD(Zone *z) {
    char buf[PATH_MAX];
    char *name = getcwd(buf, sizeof(buf));
    if (!name) {
        return PackIface(Errorf(
            "dir", "can't get current directory name: %w", LastErrNo()
        ));
    }
    i32 len = strlen(name);

    if (access(name, X_OK)) {
        return PackIface(Errorf(
            "dir", "can't open the current directory: %w", LastErrNo()
        ));
    }
    int fd = open(name, O_CLOEXEC | O_DIRECTORY | O_RDONLY);
    if (fd < 0) {
        return PackIface(Errorf(
            "dir", "can't open the current directory: %w", LastErrNo()
        ));
    }
    close(fd);

    return mkDir(z, (Str){name, len});
}

Value VChangeDir(Zone *z, CONSUME Value cwd, Str path) {
    Arena a = {};
    char buf[512];
    ArenaAddSpan(&a, buf, sizeof(buf));
    defer {
        VRelease(cwd);
        FreeArena(&a);
    }

    Str new = PathJoin(&a, VDirRef(cwd), path);
    if (access(new.a, X_OK)) {
        return PackIface(Errorf(
            "dir", "can't change directory: %w", LastErrNo()
        ));
    }

    int fd = open(new.a, O_CLOEXEC | O_RDONLY | O_DIRECTORY);
    if (fd < 0) {
        return PackIface(Errorf(
            "dir", "can't change directory: %w", LastErrNo()
        ));
    }
    close(fd);

    return mkDir(z, new);
}

T2(int, Error) OpenAt(Value cwd, Value name, int flags, mode_t mode) {
    assert(VType(cwd) == VDir);
    assert(VIsStr(name));

    Arena a = {};
    char buf[512];
    ArenaAddSpan(&a, buf, sizeof(buf));
    defer { FreeArena(&a); }

    Str full = PathJoin(&a, VDirRef(cwd), VStrRef(&name));
    int fd = open(full.a, flags, mode);
    if (fd < 0) {
        Error err = LastErrNo();
        err = Errorf("open", "can't open %q: %w", full, err);
        return (T2(int, Error)){ 0, err };
    }
    return (T2(int, Error)){ fd };
}
