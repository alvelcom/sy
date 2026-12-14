// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/prelude.h"

typedef enum {
    UnicodeL  = 0b001000,
    UnicodeLu = 0b001001,
    UnicodeLl = 0b001010,
    UnicodeLt = 0b001011,
    UnicodeLm = 0b001100,
    UnicodeLo = 0b001101,

    UnicodeM  = 0b010000,
    UnicodeMn = 0b010001,
    UnicodeMc = 0b010010,
    UnicodeMe = 0b010011,

    UnicodeN  = 0b011000,
    UnicodeNd = 0b011001,
    UnicodeNl = 0b011010,
    UnicodeNo = 0b011011,

    UnicodeP  = 0b100000,
    UnicodePc = 0b100001,
    UnicodePd = 0b100010,
    UnicodePs = 0b100011,
    UnicodePe = 0b100100,
    UnicodePi = 0b100101,
    UnicodePf = 0b100110,
    UnicodePo = 0b100111,

    UnicodeS  = 0b101000,
    UnicodeSm = 0b101001,
    UnicodeSc = 0b101010,
    UnicodeSk = 0b101011,
    UnicodeSo = 0b101100,

    UnicodeZ  = 0b110000,
    UnicodeZs = 0b110001,
    UnicodeZl = 0b110010,
    UnicodeZp = 0b110011,

    UnicodeC  = 0b111000,
    UnicodeCc = 0b111001,
    UnicodeCf = 0b111010,
    UnicodeCs = 0b111100,
    UnicodeCo = 0b111101,
    UnicodeCn = 0b111110,
} UnicodeCategory;

UnicodeCategory RuneGeneralCategory(rune code);

bool RuneIsLetter(rune code);
bool RuneIsLower(rune code);
bool RuneIsUpper(rune code);
bool RuneIsSeparator(rune c);
bool RuneNotSeparator(rune c);

rune RuneToLower(rune code);
rune RuneToUpper(rune code);

rune RuneMirrorLeft(rune c);
rune RuneMirrorRight(rune c);

i8    RuneMonoWidth(rune c);
isize StrMonoWidth(Str s);

#define BadRune ((rune)0xFFFD)
#define MaxRune ((rune)0x10FFFF)
