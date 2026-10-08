// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

// Lexer converts source text to a stream of tokens or lexems.
#pragma once

#include <stdio.h>

#include "core/arena.h"
#include "core/io.h"
#include "core/struct_format.h"

#include "source_error.h"

enum Lex : u8 {
    LNull,
    LSymbol,
    LWord,
    LNewline,
    LIndent,
    LQuote,
    LEscaped,

    LComment,

    LEnd,
};

extern char *LexTypes[LEnd];

typedef struct Lexem {
    enum Lex type;

    // all offsets are in bytes:
    i32 space; // position of a space before text
    i32 begin; // the first actual char position
    i32 end;   // the first char right after the lexem

    u32 line;
} Lexem;

DEFINE_SLICE(Lexem, Lexems);

typedef struct SrcLexem {
    Str   src;
    Lexem lexem;
} SrcLexem;

TYPE_INFO_PROTO(Lexem);
TYPE_INFO_PROTO(SrcLexem);

Error  LexemFormat(SrcLexem sl, struct Format fmt,  Writer w);
Lexems Lexer(Arena *a, Str in, SourcePos offset, SourceErrors *errs);
