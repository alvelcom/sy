// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/prelude.h"

struct Format {
    // verb controls what kind of argument we expect and how should it 
    // be presented; argument type expected by default is listed in parens,
    // use length/content modifiers to support other types:
    //
    //     signed integers (int)
    //         d    decimal
    //     unsigned integers (unsigned int)
    //         u    decimal
    //         b    binary
    //         o    octal
    //         x    hex
    //     floats (float)
    //         f    decimal float notation
    //         e    scientific notation
    //     chars (rune)
    //         c    print as utf-8 rune
    //         C    same as 'c', but escape unprinable chars
    //         U    print as U-XXXX codepoint
    //     strings (Str)
    //         s    print string as is
    //         q    print string, but escape all unprintable chars
    //     pointers (void *)
    //         p    print pointer value in a 0xXX...XX form.
    //     interface (struct {void *; void *})
    //         i    print name and pointer to the object
    //
    // For any other letter, argument is assumed to be the Formatter type:
    // in this case the `Format` method of this interface is called and
    // `struct Format` is passed without any modifications. Formatters are
    // free to interpret all flags and modifiers in a way they like to.
    rune verb;

    i32 width;
    i32 precision;

    // length/content modifiers
    bool l : 1; // for 64 bit integers, double floats, or BigStr
    bool y : 1; // bYtes: expect Bytes instead of Str
    bool z : 1; // for sizeof(void *) integers, or C-style strings
    u8 dec : 2; // 1 for decimal64, 2 for decimal128

    // format flags
    bool hash  : 1; // alternative form
    bool zero  : 1; // pad numbers with zeroes
    bool minus : 1; // left-justify
    bool plus  : 1; // number should always has a sign (+ or -)
    bool space : 1; // put space before a positive number
    bool approx: 1; // for floats: show at most precision digits after point,
                    // trim otherwise
};

#define F(...) ((struct Format){ .width = -1, .precision = -1, .approx = true, __VA_ARGS__ })
