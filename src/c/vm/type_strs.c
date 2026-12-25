// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <string.h>
#include <wctype.h>

#include "core/buffered_io.h"
#include "core/bytes.h"
#include "core/hash.h"
#include "core/defer.h"

#include "vm/value.h"
#include "vm/alloc.h"

#define XSTR_STAR  ((char)0x11)
#define XSTR_TILDE ((char)0x12)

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

u128 VStrHash(Value v, u128 chain) {
    Str s = VStrRef(&v);
    return Hash(StrToBytes(s), chain);
}

i8 VStrCompare(Value a, Value b) {
    return StrCompare(VStrRef(&a), VStrRef(&b));
}

Value vStrCmp(Zone *z, Value CONSUME a, Value CONSUME b) {
    defer { VRelease(a); VRelease(b); }
    return MkInt(VStrCompare(a, b));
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
        return (Str){ (char *)stored->a + v->str.begin, v->str.end - v->str.begin };
    } else if (VType(*v) == VXStr) {
        Stored *stored = v->ref.ptr;
        return (Str){ (char *)stored->a, v->ref.data };
    } else {
        Panicf("%q must be a string", VTypeName(*v));
    }
}

Str VStrRefEx(Arena *a, Value *v) {
    if (VIsStr(*v)) {
        return VStrRef(v);
    }
    return VStrToStr(a, *v);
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
           "cast", "expected string, got %s", VTypeName(element)
       ));
   }

   Str haystack = VStrRef(&container);
   Str needle = VStrRef(&element);
   return MkBool(-1 != StrIndex(haystack, needle));
}

Error VStrPretty(Value in, RichBlock b) {
    TRY(RichPrint(b, NO_BREAK, "\""));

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
            if (VType(in) == VXStr && (c == XSTR_STAR || c == XSTR_TILDE)) {
                TRY(RichPrint(
                    b,
                    NO_BREAK, S("\\"),
                    NO_BREAK, RED, c == XSTR_STAR ? S("*") : S("~")
                ));
                begin++;
                continue;
            }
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
    TRY(FPutLit("\"", w));

    Str s = VStrRef(&in);
    for (isize begin = 0; begin < s.len; ) {
        isize end = begin;
        for (; end < s.len && !shouldEscapeChar(s.a[end]); end++);

        if (begin != end) {
            TRY(FPuts(SUBSLICE(s, begin, end), w));
            begin = end;
        }
        if (end < s.len) {
            unsigned char c = s.a[end];
            if (VType(in) == VXStr && (c == XSTR_STAR || c == XSTR_TILDE)) {
                TRY(FPut(
                    c == XSTR_STAR ? B("\\*") : B("\\~"),
                    w
                ));
                begin++;
                continue;
            }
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
                TRY(FPuts(replace, w));
            } else {
                TRY(FPutLit("\\x", w));
                TRY(FormatU64(w, F(.verb='x', .zero=true, .width=2), c));
            }
            begin++;
        }
    }

    return FPutLit("\"", w);
}

Error vGenericStrToJSON(Value v, Writer w) {
    char buf[256];
    struct BufferedWriter bw = {
        .buf = { buf, 0, sizeof(buf) },
        .w = MkIface(JSONEscapeWriter, &w),
    };
    return UNTIL_ERROR(
        FPutLit("\"", w),
        VFormat(v, F(), MkIface(BufferedWriter, &bw)),
        BufferedWriter.Flush(&bw),
        FPutLit("\"", w)
    );
}

Error VIStrToJSON(register Value in, Writer w) {
    Bytes empty = SLICE_UNUSED(*w.self);
    bool needEscape = iStrJSONNeedEscape(in);

    if (unlikely(needEscape)) {
        Value tmp = in;
        return UNTIL_ERROR(
            FPutLit("\"", w),
            JSONEscapeBytes(StrToBytes(vIStrRef(&tmp)), w),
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
        JSONEscapeBytes(StrToBytes(s), w),
        FPutLit("\"", w)
    );
}

bool  VIsSingleLineStr(Value v) {
    if (VIsStr(v)) {
        Str s = VStrRef(&v);
        return StrIndexByte(s, '\n') < 0;
    }
    return false;
}

bool VXStrNeedQuotes(Value v) {
    Str s = VStrRef(&v);
    return StrIndexAny(s, S("\n*~")) >= 0;
}

Error VXStrWrite(Value in, Writer w) {
    Str s = VStrRef(&in);

    for (isize begin = 0; begin < s.len; ) {
        isize end = begin;
        for (; end < s.len && s.a[end] != XSTR_STAR && s.a[end] != XSTR_TILDE; end++);

        if (begin != end) {
            TRY(FPuts(SUBSLICE(s, begin, end), w));
            begin = end;
        }
        if (end < s.len) {
            unsigned char c = s.a[end];
            if (c == XSTR_STAR) {
                TRY(FPutLit("*", w));
            } else if (c == XSTR_TILDE) {
                TRY(FPutLit("~", w));
            } else {
                Panicf("unknown symbol %r (0x%02X)", c, c);
            }
        }
        begin++;
    }

    return NoError;
}

Error VStrRawWrite(Value in, Writer w) {
    if (VIsStr(in)) {
        Str ref = VStrRef(&in);
        return FPuts(ref, w);
    }
    if (VType(in) == VXStr) {
        return VXStrWrite(in, w);
    }
    return VTypeTab(in)->Format(in, F(), w);
}

Value MkSmallStr(Zone *z, ValueType type, Str s) {
    if (s.len <= 12) {
        Value out = {
            .tag = VTPlain,
            .type = type,
        };
        memcpy(&out.data8[4], s.a, s.len);
        return out;
    }

    Bytes b = ZBytes(z, s.len);
    FixedBytesWrite(&b, StrToBytes(s));
    Stored *out = (void *)b.a;
    *out = (Stored){
        .refCounter = 1,
        .size = b.cap/ValueSize - 1,
    };
    return (Value){ .ref = {
        .hdr = VTNormalHdr(type),
        .data = s.len,
        .ptr = out,
    }};
}

Str VSmallStrRef(Value *v) {
    if (v->tag == VTPlain) {
        u32 mask = u8x16EqualMask(v->simd, u8x16Zero());
        u32 len = __builtin_ctz((mask >> 4) | (1 << 12));
        return (Str){ (void *)&v->data8[4], len };
    } else {
        Stored *s = VStored(*v);
        return (Str){ (void *)&s->a[0], v->ref.data };
    }
}

Error VTermWrite(Value in, Writer w) {
    if (VIsSingleLineStr(in)) {
        Str s = VStrRef(&in);
        return FPuts(s, w);
    }
    if (VType(in) == VXStr && !VXStrNeedQuotes(in)) {
        return VXStrWrite(in, w);
    }

    return VTypeTab(in)->Format(in, F(), w);
}

Error VTermWriteln(Value in, Writer w) {
    return UNTIL_ERROR(
        VTermWrite(in, w),
        FPutLit("\n", w)
    );
}

Error VTermPretty(Value in, RichBlock b) {
    if (VIsSingleLineStr(in)) {
        Str s = VStrRef(&in);
        return RichPrint(b, NO_BREAK, s, S("\n"));
    }
    if (VType(in) == VXStr && !VXStrNeedQuotes(in)) {
        Str s = VStrRef(&in);

        for (isize begin = 0; begin < s.len; ) {
            isize end = begin;
            for (; end < s.len && s.a[end] != XSTR_STAR && s.a[end] != XSTR_TILDE; end++);

            if (begin != end) {
                TRY(RichPrint(b, NO_BREAK, SUBSLICE(s, begin, end)));
                begin = end;
            }
            if (end < s.len) {
                unsigned char c = s.a[end];
                if (c == XSTR_STAR) {
                    TRY(RichPrint(b, NO_BREAK, RED, "*"));
                } else if (c == XSTR_TILDE) {
                    TRY(RichPrint(b, NO_BREAK, RED, "~"));
                } else {
                    Panicf("unknown symbol %r (0x%02X)", c, c);
                }
            }
            begin++;
        }
        TRY(RichPrint(b, S("\n")));
        return NoError;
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
    Str s = VStrRef(&v);
    isize idx = StrIndexByte(s, '=');
    if (idx < 0) {
        return (Value2){ v, MkNull };
    }
    Value2 out = {
        VStrSlice(VBorrow(v), 0, idx),
        VStrSlice(v, idx+1, s.len),
    };
    return out;
}

Value2 VStrSplitLines(Zone *z, CONSUME Value v) {
    v = VUnBorrow(v);
    defer { VRelease(v); }

    i32 refInc = 0;

    Str str = VStrRef(&v);
    Value rest = MkEmptyStr;
    Values list = ZValues(z, 127);
    for (isize pos = 0; pos < str.len; ) {
        isize len = StrIndexByte(SHIFT(str, pos), '\n');
        if (len == -1) {
            rest = VStrSlice(VReference(v), pos, str.len);
            break;
        }
        Value cur;
        if (len <= IStrMaxLen && pos + 16 < str.len) {
            cur = MkStrFast(SUBSLICE(str, pos, pos + len));
        } else if (len <= IStrMaxLen) {
            cur = MkStr(z, SUBSLICE(str, pos, pos + len));
        } else {
            cur = v;
            cur.str.begin += pos;
            cur.str.end    = cur.str.begin + len;
            refInc++;
        }
        pos += len + 1;
        ZVALUES_APPEND(z, list, cur);
    }

    if (refInc > 0) {
        Stored *s = VStored(v);
        assert(s);
        Atomic(add_fetch, Acquire, &s->refCounter, refInc);
    }

    return (Value2){ MkListFromValues(list), rest };
}

/*
 * XStr
 */

Error XStrBytesAddEscape(Bytes *b, char x) {
    if (x == '*') {
        APPEND(*b, XSTR_STAR);
    } else if (x == '~') {
        isize len = b->len - ValueSize;
        if (len != 0) {
            return Errorf("xstr", "~ must come first");
        }
        APPEND(*b, XSTR_TILDE);
    } else {
        Panicf("invalid char '%r' (0x%02X)", x, x);
    }
    return NoError;
}

Value MkXStrFromBytes(Bytes b) {
    Stored *s = (void *)b.a;
    *s = (Stored){
        .refCounter = 1,
        .size = b.cap/ValueSize - 1,
    };
    return (Value){.ref={
        .hdr = VTSPlainHdr(VXStr),
        .data = b.len - ValueSize,
        .ptr = s,
    }};
}

Error VXStrToJSON(Value in, Writer w) {
    TRY(FPutLit("\"", w));
    {
        DECL_BUF_WRITER(buf, MkIface(EscapeWriter, &w), 64);
        TRY(VXStrWrite(in, buf));
    }
    TRY(FPutLit("\"", w));
    return NoError;
}
