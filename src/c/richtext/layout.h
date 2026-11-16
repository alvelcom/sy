// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "richtext/rich.h"

typedef struct {
    // config
    bool oneliner;
    i32  maxWidth;

    // state
    i32 lines;
    i32 maxLine;
    i32 maxWord;
    i32 left;        // for the current line: maxWidth - currently used
    i32 currentWord;

    bool noBreak;
} Wrapper;

Error RichLinkAsText(RichText t, TextStyle style, Str url, Str text);

Error WrapText(
    Wrapper *w, TextStyle style, Str text,
    Error write(void *self, TextStyle style, Str text), void *obj
);
void WrapperMerge(Wrapper *parent, Wrapper *child);

static inline i32 WrapperWidth(Wrapper *w) {
    return w->maxWidth - w->left;
}
