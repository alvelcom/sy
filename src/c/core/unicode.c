// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/bsearch.h"
#include "core/str.h"
#include "core/unicode.h"

typedef enum {
    U_L = UnicodeL >> 3,
    U_M = UnicodeM >> 3,
    U_N = UnicodeN >> 3,
    U_P = UnicodeP >> 3,
    U_S = UnicodeS >> 3,
    U_Z = UnicodeZ >> 3,
    U_C = UnicodeC >> 3,
} Major;

typedef enum {
    U_Lu = UnicodeLu & 0b111,
    U_Ll = UnicodeLl & 0b111,
    U_Lt = UnicodeLt & 0b111,
    U_Lm = UnicodeLm & 0b111,
    U_Lo = UnicodeLo & 0b111,
    U_LuLl = 0b110,           // for striped regions
    U_Mn = UnicodeMn & 0b111,
    U_Mc = UnicodeMc & 0b111,
    U_Me = UnicodeMe & 0b111,
    U_Nd = UnicodeNd & 0b111,
    U_Nl = UnicodeNl & 0b111,
    U_No = UnicodeNo & 0b111,
    U_Pc = UnicodePc & 0b111,
    U_Pd = UnicodePd & 0b111,
    U_Ps = UnicodePs & 0b111,
    U_Pe = UnicodePe & 0b111,
    U_Pi = UnicodePi & 0b111,
    U_Pf = UnicodePf & 0b111,
    U_Po = UnicodePo & 0b111,
    U_Sm = UnicodeSm & 0b111,
    U_Sc = UnicodeSc & 0b111,
    U_Sk = UnicodeSk & 0b111,
    U_So = UnicodeSo & 0b111,
    U_Zs = UnicodeZs & 0b111,
    U_Zl = UnicodeZl & 0b111,
    U_Zp = UnicodeZp & 0b111,
    U_Cc = UnicodeCc & 0b111,
    U_Cf = UnicodeCf & 0b111,
    U_Cs = UnicodeCs & 0b111,
    U_Co = UnicodeCo & 0b111,
    U_Cn = UnicodeCn & 0b111,
} Minor;

typedef struct UnicodeRange {
    u16 begin;
    u16 len   : (16-3);
    u8  minor : 3;
} UnicodeRange;
static_assert(sizeof(UnicodeRange) == 4);

typedef struct UnicodeCaseRange {
    u16 begin;
    u8  len;
    u8  minor    : 3;
    u8  hasTitle : 1;
    i32 delta;
} UnicodeCaseRange;
static_assert(sizeof(UnicodeCaseRange) == 8);

DEFINE_SLICE(UnicodeRange,     UnicodeRanges);
DEFINE_SLICE(UnicodeCaseRange, UnicodeCaseRanges);

#define MaxCode (0x10FFFF)

#include "unicode_tables.inc"

DEFINE_TUPLE3(rune, u8, bool);
DEFINE_TUPLE3(rune, UnicodeCaseRange, bool);

// returns (begin, minor, found)
static always_inline T3(rune, u8, bool) findInRange(
    rune code, BSearchU32 index, UnicodeRanges ranges
) {
    T2(i32, u32) lookup = BSearchU32Lookup(index, (u32)(code));
    code -= lookup._2;
    i32 last = MIN(lookup._1*16 + 15, ranges.len - 1);
    i32 i = lookup._1*16;
    for (; i < last; i++) {
        if (code < ranges.a[i+1].begin) {
            break;
        }
    }
    UnicodeRange r = ranges.a[i];
    if (code - r.begin <= r.len) {
        return (T3(rune, u8, bool)){ lookup._2 + r.begin, r.minor, true };
    } else {
        return (T3(rune, u8, bool)){};
    }
}

// returns (begin, range, found)
static always_inline T3(rune, UnicodeCaseRange, bool) findInCaseRange(
    rune code, BSearchU32 index, UnicodeCaseRanges ranges
) {
    T2(i32, u32) lookup = BSearchU32Lookup(index, (u32)(code));
    code -= lookup._2;
    i32 last = MIN(lookup._1*16 + 15, ranges.len - 1);
    i32 i = lookup._1*16;
    for (; i < last; i++) {
        if (code < ranges.a[i+1].begin) {
            break;
        }
    }
    UnicodeCaseRange r = ranges.a[i];
    if (code - r.begin <= r.len) {
        return (T3(rune, UnicodeCaseRange, bool)){ lookup._2 + r.begin, r, true };
    } else {
        return (T3(rune, UnicodeCaseRange, bool)){};
    }
}

bool RuneIsLetter(rune code) {
    if (code < 0x80) {
        return
            ('a' <= code && code <= 'z') ||
            ('A' <= code && code <= 'Z');
    }
    T3(rune, u8, bool) lookup = findInRange(code, rangeLIndex, rangeL);
    return lookup._3;
}

bool RuneIsLower(rune code) {
    if (code < 0x80) {
        return 'a' <= code && code <= 'z';
    }
    T3(rune, u8, bool) lookup = findInRange(code, rangeLIndex, rangeL);
    if (!lookup._3) {
        return false;
    }
    if (lookup._2 == U_LuLl) {
        return (code - lookup._1) & 1;
    }
    return lookup._2 == U_Ll;
}

bool RuneIsUpper(rune code) {
    if (code < 0x80) {
        return 'A' <= code && code <= 'Z';
    }
    T3(rune, u8, bool) lookup = findInRange(code, rangeLIndex, rangeL);
    if (!lookup._3) {
        return false;
    }
    if (lookup._2 == U_LuLl) {
        return !((code - lookup._1) & 1);
    }
    return lookup._2 == U_Lu;
}

rune RuneToLower(rune code) {
    if (code < 0x80) {
        return 'A' <= code && code <= 'Z' ? code - 'A' + 'a' : code;
    }
    T3(rune, UnicodeCaseRange, bool) lookup = findInCaseRange(code, caseRangesIndex, caseRanges);
    if (!lookup._3 || lookup._2.minor == U_Ll) {
        return code;
    }
    if (lookup._2.minor == U_LuLl) {
        return code + ((code - lookup._1) & 1);
    }
    return code + lookup._2.delta;
}

rune RuneToUpper(rune code) {
    if (code < 0x80) {
        return 'a' <= code && code <= 'z' ? code - 'a' + 'A' : code;
    }
    T3(rune, UnicodeCaseRange, bool) lookup = findInCaseRange(code, caseRangesIndex, caseRanges);
    if (!lookup._3 || lookup._2.minor == U_Lu) {
        return code;
    }
    if (lookup._2.minor == U_LuLl) {
        return code - ((code - lookup._1) & 1);
    }
    if (unlikely(lookup._2.minor == U_Lt)) {
        // convert title to lower and then to upper
        return RuneToUpper(code + lookup._2.delta);
    }
    return code + lookup._2.delta;
}

UnicodeCategory RuneGeneralCategory(rune code) {
    switch (code) {
    case '0'...'9': return UnicodeN;
    case 'a'...'z': return UnicodeL;
    default:
        T3(rune, u8, bool) lookup = findInRange(code, rangeMajorIndex, rangeMajor);
        return lookup._3 ? lookup._2 << 3 : UnicodeC;
    }
}

i8 RuneMonoWidth(rune c) {
    if (c < 0x80) {
        if ((0x000 <= c && c <= 0x01F) || (0x07F <= c && c <= 0x09F)) {
            return 0;
        }
        return 1;
    }
    T3(rune, u8, bool) lookup = findInRange(c, rangeMonoIndex, rangeMono);
    return lookup._3 ? lookup._2 : 1;
}

isize StrMonoWidth(Str s) {
    isize width = 0;
    for (isize i = 0; i < s.len; ) {
        rune r = StrNextRune(s, &i);
        width += RuneMonoWidth(r);
    }
    return width;
}

// false, if it's letter, number or blocks/emoji (So); otherwise true
bool RuneIsSeparator(rune c) {
    return !RuneNotSeparator(c);
}

bool RuneNotSeparator(rune c) {
    if (c < 0x80) {
        return ('0' <= c && c <= '9') || ('A' <= c && c <= 'Z') || ('a' <= c && c <= 'z');
    }

    switch (RuneGeneralCategory(c)) {
    case UnicodeL: 
    case UnicodeN:
        return true;

    default:
        return false;

    case  UnicodeS:
    }

    T3(rune, u8, bool) lookup = findInRange(c, rangeSIndex, rangeS);
    return lookup._3 ? (lookup._2 == U_So) : false;
}

static const u16 mirrorPairs[][2] = {
    {L'(', L')'},   {L'[', L']'}, {L'{', L'}'}, {L'«', L'»'},
    {L'‘', L'’'},   {L'“', L'”'}, {L'‹', L'›'}, {L'⁅', L'⁆'},
    {L'⁽', L'⁾'},   {L'₍', L'₎'}, {L'⌈', L'⌉'}, {L'⌊', L'⌋'},
    {L'〈', L'〉'}, {L'❨', L'❩'}, {L'❪', L'❫'}, {L'❬', L'❭'},
    {L'❮', L'❯'},   {L'❰', L'❱'}, {L'❲', L'❳'}, {L'❴', L'❵'},
    {L'⟅', L'⟆'},   {L'⟦', L'⟧'}, {L'⟨', L'⟩'}, {L'⟪', L'⟫'},
    {L'⟬', L'⟭'},   {L'⟮', L'⟯'}, {L'⦃', L'⦄'}, {L'⦅', L'⦆'},
    {L'⦇', L'⦈'},   {L'⦉', L'⦊'}, {L'⦋', L'⦌'}, {L'⦍', L'⦐'},
    {L'⦏', L'⦎'},   {L'⦑', L'⦒'}, {L'⦓', L'⦔'}, {L'⦗', L'⦘'},
    {L'⧘', L'⧙'},   {L'⧚', L'⧛'}, {L'⧼', L'⧽'},
    {L'﹙', L'﹚'}, {L'﹛', L'﹜'},
    {L'﹝', L'﹞'}, {L'（', L'）'},
    {L'［', L'］'}, {L'｛', L'｝'},
    {L'｢', L'｣'},
};

rune RuneMirrorLeft(rune c) {
    if (c < 0x80) {
        switch (c) {
        case U')': return U'(';
        case U']': return U'[';
        case U'}': return U'{';
        default:   return c;
        }
    }
    
    for (i32 i = 0; i < ARRAY_LEN(mirrorPairs); i++) {
        if (mirrorPairs[i][1] == c) {
            return mirrorPairs[i][0];
        }
    }
    return c;
}

rune RuneMirrorRight(rune c) {
    if (c < 0x80) {
        switch (c) {
        case U'(': return U')';
        case U'[': return U']';
        case U'{': return U'}';
        default:   return c;
        }
    }

    for (i32 i = 0; i < ARRAY_LEN(mirrorPairs); i++) {
        if (mirrorPairs[i][0] == c) {
            return mirrorPairs[i][1];
        }
    }
    return c;
}

