// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <ctype.h>

#include "core/unicode.h"

#include "cmd/sy/term.h"

// Calculate terminal (monospace) width of a string, taking into account some
// escape sequences
isize TermWidth(Str in, bool *hasWides, bool *hasEsc) {
    isize width = 0;
    bool seenWides = false;
    bool seenEscapes = false;

    // https://vt100.net/emu/dec_ansi_parser
    enum { sGround, sEscape, sCSIEntry, sCSIInter } state = sGround;
    for (isize i = 0; i < in.len; ++i) {
        u8 c = in.a[i];

        switch (state) {
        notSupported:
            state = sGround;
            /* fallthrough */
        case sGround:
            if (c >= 0b11000000) {
                rune r = StrNextRune(in, &i);
                i8 w = RuneMonoWidth(r);
                width += w;
                seenWides |= w > 1;
            } else if (c == 0x1B) {
                state = sEscape;
            } else {
                width++;
            }
            break;

        case sEscape:
            seenEscapes = true;
            if (c == '[') {
                state = sCSIEntry;
            } else {
                state = sGround;
            }
            break;

        case sCSIEntry:
            if (0x20 <= c && c <= 0x2F) {
                state = sCSIInter;
            } else if (0x40 <= c && c <= 0x7E) {
                state = sGround;
            } else if (!(0x30 <= c && c <= 0x3F)) {
                goto notSupported;
            }
            break;

        case sCSIInter:
            if (0x40 <= c && c <= 0x7E) {
                state = sGround;
            } else if (!(0x20 <= c && c <= 0x2F)) {
                goto notSupported;
            }
            break;
        }
    }

    if (hasWides) {
        *hasWides = seenWides;
    }
    if (hasEsc) {
        *hasEsc = seenEscapes;
    }
    return width;
}

Str2 TermSplitAt(Str in, usize pos) {
    pos = CLAMP((isize)pos, (isize)0, in.len);
    return (Str2){
        SUBSLICE(in, 0, pos),
        SUBSLICE(in, pos, in.len)
    };
}

Str2 TermSplitBySpace(Str in, usize pos) {
    isize lastSpace = -1;
    for (i32 i = 0; i < in.len && i < pos; i++) {
        if (isspace(in.a[i])) {
            lastSpace = i;
        }
        if (i + 1 == in.len) {
            return (Str2){ in };
        }
    }
    if (lastSpace <= 0) {
        return TermSplitAt(in, pos);
    }
    return (Str2){
        SUBSLICE(in, 0, lastSpace),
        SUBSLICE(in, lastSpace + 1, in.len),
    };
}

Coords TermUpdateCursor(Coords cursor, i32 screenWidth, Str s) {
    for (isize pos = 0; pos < s.len; ) {
        rune r = StrNextRune(s, &pos);
        i32 w = RuneMonoWidth(r);
        if (cursor.x + w < screenWidth) {
            cursor.x += w;
        } else if (cursor.x + w == screenWidth) {
            cursor.x = 0;
            cursor.y++;
        } else {
            cursor.x = w;
            cursor.y++;
        }
    }
    return cursor;
}

