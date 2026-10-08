// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "richtext/layout.h"
#include "richtext/rich.h"

typedef struct {
    Coords size;

    bool noEscapes : 1; // disable all style escape sequences
    bool noLinks   : 1;
    bool darkMode  : 1;
} TermFeatures;

typedef struct {
    Writer writer;
    TextStyle current;
    TermFeatures *features;
} TermLineRenderer;
IMPLEMENT_PROTO(RichText, TermLineRichText, TermLineRenderer);

typedef struct {
    TermLineRenderer *line;
    Wrapper wrapper;
    i32     indent;
    bool    newline;
} TermBlockRenderer;
IMPLEMENT_PROTO(RichText,  TermBlockRichText,  TermBlockRenderer);
IMPLEMENT_PROTO(RichBlock, TermBlockRichBlock, TermBlockRenderer);

typedef struct {
    Collapsable spec;

    struct {
        TermBlockRenderer block;
        TermLineRenderer line;
        struct Accumulator acc;
        Writer output;
    } one, multi;

    isize items;

    bool   mustBeMultiLine;
} TermCollapser;
IMPLEMENT_PROTO(RichText,  TermCollapserRichText,  TermCollapser);
IMPLEMENT_PROTO(RichBlock, TermCollapserRichBlock, TermCollapser);
IMPLEMENT_PROTO(RichList,  TermCollapserRichList,  TermCollapser);

