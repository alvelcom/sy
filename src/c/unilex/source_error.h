// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include <stdarg.h>

#include "core/error.h"

extern const Str ReplPath;

// SourcePos is a byte position in a source file. Each loaded file has it's own range,
// hence SourcePos is a globally unique source position identifier.
typedef i32 SourcePos;

// [0, SourcePosTrap) is a prohibited range, it's used to detect errors.
#define SourcePosTrap ((SourcePos)(1024*1024))

typedef struct {
    SourcePos begin, end; // [begin, end)
} SourceRange;
TYPE_INFO_PROTO(SourceRange);

struct SourceError {
    SourceRange range;
    Str         msg;
};
IMPLEMENT_PROTO(Error, SourceError, struct SourceError);
DEFINE_SLICE(struct SourceError *, SourceErrors);

typedef struct {
    i32 lineNumber; // position of the first line
    i32 runeNumber; // position of the first letter in a line
    Str text;       // full line text
    i32 begin, end; // in `text`
} SourceRangeInfo;
SourceRangeInfo GetSourceRangeInfo(Str src, SourceRange file, SourceRange target);

struct SourceError *MkSourceError(SourceRange range, const char *fmt, va_list ap);

