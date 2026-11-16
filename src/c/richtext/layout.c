// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <ctype.h>

#include "core/reflection.h"
#include "core/unicode.h"

#include "richtext/layout.h"

static Str2 strSplitAt(Str in, isize pos) {
    pos = CLAMP(pos, (isize)0, in.len);

    Str left = SUBSLICE(in, 0, pos);
    while (left.len > 0 && LAST(left) == ' ') {
        left.len--;
    }

    Str right = SUBSLICE(in, pos, in.len);
    while (right.len > 0 && IDX(right, 0) == ' ') {
        right.a++;
        right.len--;
    }

    return (Str2){ left, right };
}

typedef enum {
    WASymbol,    // a normal letter inside a word, no breaks
    WARemember,  // remember to backtrack and break a line here
    WABacktrack, // break a line at a previously remembered position
    WANewline,   // break a line after this symbol
    WASplit,     // the current word is too long, have to split it midway
    WALimitError // only for oneliners, when it doesn't fit a line
} WrapAction;

static const Str wrapActionStr[] = {
    [WASymbol] = S("WASymbol"),
    [WARemember] = S("WARemember"),
    [WABacktrack] = S("WABacktrack"),
    [WANewline] = S("WANewline"),
    [WASplit] = S("WASplit"),
    [WALimitError] = S("WALimitError"),
};
TYPE_INFO_PROTO(WrapAction);
TYPE_INFO_ENUM(WrapAction, wrapActionStr);

static WrapAction ingest(
    Wrapper *w, TextStyle style, bool haveBreak, rune r, i32 runeWidth
) {
    if (r == '\n') {
        return WANewline;
    }

    if (w->left < runeWidth) {
        if (w->oneliner) {
            return WALimitError;
        }
        if (style.breaks != False && isspace(r)) {
            return WANewline;
        }
        if (haveBreak) {
            return WABacktrack;
        }
        if (style.breaks != False && w->currentWord >= w->maxWidth) {
            return WASplit;
        }
        return WASymbol;
    }

    // Don't split after this symbols
    switch (r) {
    case '"':
    case '\'':
    case U'«':
    case U'»':
    case '-':
        return WASymbol;
    }
    return RuneIsSeparator(r) && style.breaks != False ? WARemember : WASymbol;
}

Error WrapText(
    Wrapper *w, TextStyle style, Str text,
    Error write(void *self, TextStyle style, Str text), void *obj
) {
    if (text.len == 0) {
        return write(obj, style, text);
    }

    isize lastBreak = w->left < w->maxWidth && !w->noBreak ? 0 : -1;

    for (isize pos = 0; pos < text.len; ) {
        isize prev = pos;
        rune r = StrNextRune(text, &pos);
        i32 width = RuneMonoWidth(r);

        WrapAction wa = ingest(w, style, lastBreak != -1, r, width);
        //Printf("%c (lastBreak = %d) -> %v\n", r, lastBreak, MkIface(WrapActionTI, &wa));
        switch (wa) {
        case WASymbol: {
            w->currentWord += width;
            w->left -= width;
            w->maxWord = MAX(w->maxWord, w->currentWord);
            w->noBreak = true;
            break;
        }
        case WARemember: {
            w->left -= width;
            w->currentWord = 0;
            lastBreak = pos;
            w->maxLine = MAX(w->maxLine, w->maxWidth - w->left);
            w->noBreak = false;
            break;
        }
        case WABacktrack: {
            Str2 split = strSplitAt(text, lastBreak);
            TRY(write(obj, style, split._1));
            TRY(write(obj, style, S("\n")));
            text = split._2;
            pos = 0;
            w->left = w->maxWidth;
            w->currentWord = 0;
            w->lines++;
            w->noBreak = true;
            lastBreak = -1;
            break;
        }
        case WANewline: {
            TRY(write(obj, style, SUBSLICE(text, 0, prev)));
            text = SUBSLICE(text, pos, text.len);
            pos = 0;
            w->currentWord = 0;

            if (w->oneliner) {
                // ignore \n in oneliners
                break;
            }
            TRY(write(obj, style, S("\n")));
            w->maxLine = MAX(w->maxLine, w->maxWidth - w->left);
            w->left = w->maxWidth;
            w->lines++;
            w->noBreak = true;
            lastBreak = -1;
            break;
        }
        case WASplit: {
            TRY(write(obj, style, SUBSLICE(text, 0, prev)));
            TRY(write(obj, style, S("\n")));
            text = SUBSLICE(text, prev, text.len);
            pos = 0;
            w->left = w->maxWidth;
            w->currentWord += width;
            w->maxWord = MAX(w->maxWord, w->currentWord);
            w->lines++;
            w->noBreak = true;
            lastBreak = -1;
            break;
        }
        case WALimitError: {
            return ErrEnough;
        }
        }
    }

    if (text.len > 0) {
        TRY(write(obj, style, text));
        w->maxLine = MAX(w->maxLine, w->maxWidth - w->left);
    }
    w->currentWord = 0;
    return NoError;
}

void WrapperMerge(Wrapper *parent, Wrapper *child) {
    i32 diff = parent->maxWidth - child->maxWidth;
    if (diff < 0 && diff >= child->maxWidth) {
        diff = 0;
    }

    parent->lines += child->lines;
    parent->maxWord = MAX(parent->maxWord, child->maxWord + diff);
    parent->maxLine = MAX(parent->maxLine, child->maxLine + diff);
    parent->left = child->left;
    parent->currentWord = 0;
}
