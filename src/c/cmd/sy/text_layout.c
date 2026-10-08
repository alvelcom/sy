// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "text_layout.h"

#include "core/defer.h"
#include "core/strbuf.h"
#include "core/fmt.h"

#include "cmd/sy/term.h"

Strs Tabulate(Arena *a, Strss rows) {
    Arena *local = NewArena();
    defer { FreeArena(local); }

    Strs out = ARENA_MAKE_SLICE(a, Strs, rows.len, rows.len);

    i32s widths = {};

    for (i32 begin = 0; begin < rows.len; begin++) {
        i32 cols = rows.a[begin].len;

        widths.len = 0; // reuse
        for (i32 i = 0; i < cols; i++) {
            APPEND_ARENA(local, widths, 0);
        }

        i32 end = begin;
        while (end < rows.len && cols == rows.a[end].len) {
            end++;
        }

        isize utf8Extra = 0;
        for (i32 i = begin; i < end; i++) {
            for (i32 j = 0; j < cols; j++) {
                isize width = TermWidth(rows.a[i].a[j], NULL, NULL);
                utf8Extra  += MAX((isize)0, rows.a[i].a[j].len - width);
                widths.a[j] = MAX(widths.a[j], (i32)width);
            }
        }

        i32 lineWidth = 0;
        for (i32 j = 0; j < cols; j++) {
            lineWidth += (j > 0) + widths.a[j];
        }

        StrBuf text = ARENA_MAKE_SLICE(
            a, StrBuf, 0, (end - begin) * lineWidth + utf8Extra
        );
        for (i32 i = begin; i < end; i++) {
            Strs row = rows.a[i];
            
            isize pos = text.len;
            for (i32 j = 0; j < cols; j++) {
                if (j) {
                    APPEND_LOCAL(text, ' ');
                }
                StrBufWrite(&text, row.a[j]);

                if (j + 1 == cols) {
                    continue;
                }
                for (i32 k = TermWidth(row.a[j], NULL, NULL); k < widths.a[j]; k++) {
                    APPEND_LOCAL(text, ' ');
                }
            }

            out.a[i] = (Str){&text.a[pos], text.len - pos};
        }
        begin = end;
    }

    return out;
}

typedef struct {
    i32 minLen, maxLen;
    i32 total;
    i32 utf8Extra;
    i32 nonEmpty;
} CellStat;
DEFINE_SLICE(CellStat, CellStats);

static void updateCellStat(CellStat *stat, Str cell) {
    i32   width  = TermWidth(cell, NULL, NULL);
    stat->total += width;
    stat->maxLen = MAX(stat->maxLen, width);
    stat->minLen = MIN(stat->minLen, width);
    stat->utf8Extra = cell.len - width;
    if (width > 0) {
        stat->nonEmpty++;
    }
}

#define BOLD(s) "\e[1m" s "\e[22m"
#define DIM(s)  "\e[38;5;242m" s "\e[0m"
#define CURS(s) "\e[3m" s "\e[23m"

T2(Strs, i32) RenderValueAndDescription(
    Arena *a, Str2s rows, i32 targetWidth, i32 maxHeight
) {
    if (rows.len == 0) {
        return (T2(Strs, i32)){};
    }

    CellStat name = { .minLen = INT32_MAX };
    CellStat desc = { .minLen = INT32_MAX };
    for (i32 i = 0; i < rows.len; i++) {
        updateCellStat(&name, rows.a[i]._1);
        updateCellStat(&desc, rows.a[i]._2);
    }

    f32 minWaste = 1e10;
    i32 optimumAt = -1;
    for (i32 left = 1; left < MIN(name.maxLen + 2, targetWidth - 2); left++) {
        i32 right = targetWidth - 1 - left;
        i32 spaces = 0;
        i32 height = 0;
        i32 i;
        for (i = 0; i < rows.len; i++) {
            i32 rowSpaces = 0;

            i32 acc = TermWidth(rows.a[i]._1, NULL, NULL) + 1;
            while (acc > left) {
                acc -= targetWidth;
                height++;
                if (acc < 0) {
                    rowSpaces += -acc;
                    acc = 0;
                }
            }
            rowSpaces += left - acc;

            acc = TermWidth(rows.a[i]._2, NULL, NULL);
            while (acc > right) {
                acc -= right;
                height++;
                rowSpaces += left + 1;
            }

            if (height > maxHeight) {
                i++;
                break;
            }

            spaces += rowSpaces;
        }
        f32 waste = (f32)spaces / (f32)i;
        if (waste < minWaste) {
            minWaste = waste;
            optimumAt = left;
        }
    }

    Strs out = {};
    i32 i;
    for (i = 0; i < rows.len; i++) {
        i32 heightBefore = out.len;

        for (Str cell = rows.a[i]._1; cell.len > 0; ) {
            Str2 split = TermSplitBySpace(cell, targetWidth);
            APPEND_ARENA(a, out, split._1);
            cell = split._2;
        }
        if (TermWidth(rows.a[i]._2, NULL, NULL) == 0) {
            if (out.len > maxHeight) {
                out = SUBSLICE(out, 0, heightBefore);
                break;
            }
            continue;
        }

        i32 left = TermWidth(LAST(out), NULL, NULL);
        i32 padding = 0;
        if (left < optimumAt) {
            padding = optimumAt - left;
        } else {
            APPEND_ARENA(a, out, S(""));
            padding = optimumAt;
        }
        LAST(out) = APrintf(a, "%s%s", LAST(out), SUBSLICE(spaces, 0, padding));

        i32 rightWidth = targetWidth - optimumAt;
        for (Str cell = rows.a[i]._2; cell.len > 0; ) {
            Str2 split = TermSplitBySpace(cell, rightWidth);
            LAST(out) = APrintf(a, "%s" DIM("%s"), LAST(out), split._1);
            cell = split._2;
            if (cell.len > 0) {
                APPEND_ARENA(a, out, SUBSLICE(spaces, 0, optimumAt));
            }
        }

        if (out.len > maxHeight) {
            out = SUBSLICE(out, 0, heightBefore);
            break;
        }
    }

    return (T2(Strs, i32)){ out, i };
}
