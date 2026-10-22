// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/defer.h"
#include "core/fmt.h"
#include "core/reflection.h"

#include "richtext/rich.h"
#include "unilex/source_error.h"

const Str ReplPath = S("<-REPL->");

static void errError(void *self, Writer w) {
    struct SourceError *e = self;
    FREE(FPuts(e->msg, w));
}

TYPE_INFO_FIELDS(SourceRange)
    TIFIELD(SourceRange, begin, &i32TI),
    TIFIELD(SourceRange, end,   &i32TI),
END_TYPE_INFO_FIELDS
TYPE_INFO_FIELDS_(SourceError, struct SourceError)
    TIFIELD(struct SourceError, range, &SourceRangeTI),
    TIFIELD(struct SourceError, msg,   &StrTI),
END_TYPE_INFO_FIELDS

IMPLEMENT_CUSTOM(Error, SourceError, struct SourceError)
    .selfTI = &SourceErrorTI,
    .Error = errError,
    .Free  = free,
END_IMPLEMENT

SourceRangeInfo GetSourceRangeInfo(Str src, SourceRange file, SourceRange target) {
    assert(file.begin <= target.begin);
    assert(target.end <= file.end);

    target.begin -= file.begin;
    target.end   -= file.begin;

    i32 line = 1;
    i32 lineBegin = 0;
    for (i32 i = 0; i < target.begin; i++) {
        if (IDX(src, i) == '\n') {
            line++;
            lineBegin = i + 1;
        }
    }

    i32 runes = 1;
    isize pos = lineBegin;
    while (pos < target.begin) {
        StrNextRune(src, &pos);
        runes++;
    }
    i32 lineEnd = target.end;
    for (; lineEnd < src.len && src.a[lineEnd] != '\n'; lineEnd++);

    return (SourceRangeInfo){
        .lineNumber = line,
        .runeNumber = runes,
        .text  = SUBSLICE(src, lineBegin, lineEnd),
        .begin = target.begin - lineBegin,
        .end   = target.end   - lineBegin,
    };
}

struct SourceError *MkSourceError(SourceRange range, const char *fmt, va_list ap) {
    isize hdr = sizeof(struct SourceError);
    assert(hdr < 128);
    Bytes buf = { aligned_alloc(16, 128), hdr, 128 };

    SHOULD_PASS(FVPrintf(MkIface(BytesWriter, &buf), fmt, ap));

    struct {
        struct SourceError se;
        char buf[];
    } *err = (void *)buf.a;

    err->se = (struct SourceError){
        .range = range,
        .msg = { err->buf, buf.len - hdr },
    };

    return &err->se;
}
