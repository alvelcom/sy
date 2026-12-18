// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <ctype.h>

#include "core/buffered_io.h"
#include "core/unicode.h"

#include "vm/command.h"
#include "vm/tablebuilder.h"
#include "vm/linebuilder.h"

/*
 * `from columns` parses tables like this one:
 *
 * USER    PID %CPU %MEM    VSZ   RSS TTY   STAT  TIME COMMAND
 * root      1  0.0  0.0  38236 20608 ?     Ss    0:21 /usr/lib/systemd/systemd --sw
 * root      2  0.0  0.0      0     0 ?     S     0:00 [kthreadd]
 * root      3  0.0  0.0      0     0 ?     S     0:00 [pool_workqueue_release]
 * root      4  0.0  0.0      0     0 ?     I<    0:00 [kworker/R-rcu_gp]
 * root      5  0.0  0.0      0     0 ?     I<    0:00 [kworker/R-sync_wq]
 * root      6  0.0  0.0      0     0 ?     I<    0:00 [kworker/R-kvfree_rcu_reclaim
 * root      7  0.0  0.0      0     0 ?     I<    0:00 [kworker/R-slub_flushwq]
 * root      8  0.0  0.0      0     0 ?     I<    0:00 [kworker/R-netns]
 * paul   1495  0.0  0.0 939496 29164 ?     Ssl   0:22 /usr/bin/wireplumber
 * paul   1497  0.0  0.0 528160 33476 ?     SLsl  6:47 /usr/bin/pipewire-pulse
 * paul   1500  0.3  0.6 3094480 439508 ?   Sl   86:26 /usr/bin/kwin_wayland --wayla
 * paul   1503  0.0  0.0 268899644 25096 ?  SNsl  0:00 /usr/libexec/kf6/baloo_file
 * paul   1523  0.0  0.0 927856 18356 ?     Ssl   0:09 /usr/libexec/xdg-desktop-port
 * paul   1537  0.0  0.0 530772  6496 ?     Ssl   0:01 /usr/libexec/xdg-permission-s
 * paul   1549  0.0  0.0 904384  7616 ?     Ssl   0:00 /usr/libexec/xdg-document-por
 * root   1556  0.0  0.0   2576  2028 ?     Ss    0:00 fusermount3 -o rw,nosuid,node
 * root   1585  0.0  0.0 470260 27420 ?     Ssl   0:11 /usr/sbin/rsyslogd -n
 * root   1628  0.0  0.0      0     0 ?     S<    0:00 [krfcommd]
 * paul   1662  0.0  0.1 559800 86332 ?     Sl   11:47 /usr/bin/Xwayland :0 -auth /r
 *
 * To parse it properly it gathers stats for character position in the first
 * pass, then it estimates column sizes and cuts lines into cells.
 *
 */

typedef struct {
    i32 space;
    i32 text;
} colStat;
DEFINE_SLICE(colStat, colStats);

static Error fromColumns(void *, VM *vm) {
    defer { VMArgsRestore(vm); }

    Bytes buf = {};
    Arena *a = &(Arena){};
    defer { free(buf.a); FreeArena(a); }

    Strs lines = {};
    colStats first = {};
    colStats stats = {};

    for (i32 i = 0; ; i++) {
        buf.len = 0;
        Error err = NextLineAppend(vm->zone, &vm->in, &buf);
        if (err.tab && ErrEq(err, ErrEOF)) {
            break;
        } else if (err.tab) {
            return err;
        }
        
        Str s = StrCopy(a, BytesToStr(buf));
        APPEND_ARENA(a, lines, s); 

        isize pos = 0;
        for (isize j = 0; j < s.len; ) {
            rune r = StrNextRune(s, &j);
            i32 w = RuneMonoWidth(r);

            while (stats.len <= pos) {
                APPEND_ARENA(a, stats, (colStat){});
            }
            while (i == 0 && first.len <= pos) {
                APPEND_ARENA(a, first, (colStat){});
            }

            colStat *s = &IDX(stats, pos);
            if (isspace(r)) {
                s->space++;
            } else {
                s->text++;
            }
            if (i == 0) {
                IDX(first, pos) = *s;
            }

            pos += w;
            if (pos >= 32*1024) {
                return Errorf("columns", "input string is way too long");
            }
        }
    }
    
    i32s columns = {};
    {
        i32 i = 0;

        // consume space before all columns
        while (i < stats.len && stats.a[i].text == 0) i++;

        while (i < stats.len) {
            // here starts the column
            APPEND_ARENA(a, columns, i);

            // consume column text
            for (; i < stats.len; i++) {
                if (i < first.len && first.a[i].text > 0) {
                    continue;
                }

                i32 n = stats.a[i].text + stats.a[i].space;
                if (stats.a[i].space > n/2) {
                    break;
                }
            }

            // consume space after column
            for (; i < stats.len; i++) {
                if (i >= first.len) {
                    // header is over, put rest of the line in this column
                    i = stats.len;
                    break;
                }
                if (first.a[i].text > 0) {
                    break;
                }

                i32 n = stats.a[i].text + stats.a[i].space;
                if (stats.a[i].text > n/2) {
                    break;
                }
            }
        }
    }

    /*
    for (i32 i = 0; i < 30; i++) {
        Printf(
            " %2d: '%c' %3d spaces, %3d chars\n",
            i, i < lines.a[0].len ? lines.a[0].a[i] : ' ',
            stats.a[i].space, stats.a[i].text
        );
    }
    Printf("columns = %v\n", MkIface(i32sTI, &columns));
    */

    if (columns.len == 0) {
        return NoError;
    }

    MemValues hdr = ARENA_MAKE_SLICE(a, MemValues, columns.len, columns.len);
    for (i32 i = 0; i < columns.len; i++) {
        i32 end = i + 1 < columns.len ? columns.a[i + 1] : lines.a[0].len;
        Str text = SUBSLICE(lines.a[0], columns.a[i], end);
        hdr.a[i].v = MkStr(vm->zone, StrTrimSpaces(text));
    }

    Value type = MkRecordType(vm->zone, M2Vs(hdr));
    TableBuilder tb;
    TBInit(&tb, vm->zone, type, &vm->out);
    defer { VRelease(type); }

    Error err = {};
    for (i32 i = 1; i < lines.len; i++) {
        Str line = lines.a[i];
        i32 pos = columns.a[0];
        for (i32 j = 0; j < columns.len; j++) {
            i32 begin = pos;
            i32 end;
            if (j == columns.len - 1) {
                end = line.len;
            } else {
                end = MAX(pos, columns.a[j + 1] - 1);
                while (end < line.len && !isspace(line.a[end])) {
                    end++;
                }
            }
            Str cell = SUBSLICE(line, begin, end);
            TBAppendStr(&tb, StrTrimSpaces(cell));
            pos = end;
        }

        err = TBRow(&tb);
        if (err.tab) {
            break;
        }
    }

    return ErrJoin(ErrSkip(err, ErrEnough), TBFlush(&tb)); 
}

IMPLEMENT_CUSTOM(Cmd, FromColumnsCmd, Empty)
    .Run = fromColumns
END_IMPLEMENT

static Error computeHdrLengths(i32s widths, Values columns) {
    Discard d;
    UnicodeStat stat;
    Writer w = InitUnicodeStat(&stat, InitDiscard(&d));

    for (i32 i = 0; i < columns.len; i++) {
        Value cell = columns.a[i];

        stat.monoWidth = 0;
        TRY(VTermWrite(cell, w));
        TRY(ICALL(w, Flush));

        IDX(widths, i) = MAX((i32)stat.monoWidth, IDX(widths, i));
    }

    return NoError;
}

static Error computeLengths(i32s widths, Values columns, Value row) {
    row = VBorrow(row);

    Discard d;
    UnicodeStat stat;
    Writer w = InitUnicodeStat(&stat, InitDiscard(&d));

    for (i32 i = 0; i < columns.len; i++) {
        Value cell = VTypeTab(row)->Index(row, columns.a[i]);

        stat.monoWidth = 0;
        TRY(VTermWrite(cell, w));
        TRY(ICALL(w, Flush));

        IDX(widths, i) = MAX((i32)stat.monoWidth, IDX(widths, i));
    }

    return NoError;
}

static Error printHdr(i32s widths, Values columns, Writer w) {
    Bytes buf = {};
    defer { free(buf.a); }

    for (i32 i = 0; i < columns.len; i++) {
        if (i) {
            FPutLit(" ", w);
        }

        buf.len = 0;
        Value cell = columns.a[i];
        TRY(VTermWrite(cell, MkIface(BytesWriter, &buf)));
        i32 width = i == columns.len - 1 ? -1 : widths.a[i];
        TRY(FormatStr(w, F(.width = width), BytesToStr(buf)));
    }

    return FPutLit("\n", w);
}

static Error printRow(i32s widths, Values columns, Value row, Writer w) {
    row = VBorrow(row);

    Bytes buf = {};
    defer { free(buf.a); }

    for (i32 i = 0; i < columns.len; i++) {
        Value cell = VTypeTab(row)->Index(row, columns.a[i]);

        if (i) {
            FPutLit(" ", w);
        }

        buf.len = 0;
        TRY(VTermWrite(cell, MkIface(BytesWriter, &buf)));
        i32 width = i == columns.len - 1 ? -1 : widths.a[i];
        TRY(FormatStr(w, F(.width = width), BytesToStr(buf)));
    }

    return FPutLit("\n", w);
}

static Error toColumns(void *, VM *vm) {
    defer { VMArgsRestore(vm); }

    Value row = SourceNext(vm->zone, &vm->in);
    if (IS(row, Error)) {
        return ErrSkip(AS(row, Error), ErrEOF);
    }
    defer { VRelease(row); }
    Value keys = MapKeys(vm->zone, VBorrow(row));
    defer { VRelease(keys); }
    Values columns = VListValues(keys);

    Value rows = SourceNextAll(vm->zone, &vm->in);
    if (IS(rows, Error)) {
        return ErrSkip(AS(rows, Error), ErrEOF);
    }
    defer { VRelease(rows); }

    i32s widths = { calloc(columns.len, sizeof(i32)), columns.len };
    defer { free(widths.a); }

    TRY(computeHdrLengths(widths, columns));
    TRY(computeLengths(widths, columns, row));
    Values rows_ = VListValues(rows);
    for (i32 i = 0; i < rows_.len; i++) {
        TRY(computeLengths(widths, columns, rows_.a[i]));
    }

    Writer w = MkIface(SinkWriter, &vm->out);
    defer { WriterFlush(w); }

    TRY(printHdr(widths, columns, w));
    TRY(printRow(widths, columns, row, w));
    for (i32 i = 0; i < rows_.len; i++) {
        TRY(printRow(widths, columns, rows_.a[i], w));
    }

    return NoError;
}

IMPLEMENT_CUSTOM(Cmd, ToColumnsCmd, Empty)
    .Run = toColumns
END_IMPLEMENT


/*
 * `from single columns` parses similar to awk, i.e. it ignores all leading and
 * trailing spaces and splits the line by space, ignoring empty strings:
 *
 *   " a b    c d " => ["a", "b", "c", "d"]  
 *
 * `to single columns` joins by space, hence it's the same as `to single spaces`
 */

static Error awkSplit(void *, VM *vm, i32 inLen) {
    assert(inLen == 1);
    assert(vm->argstack.len == 1);

    Value v = MTake(&vm->argstack.a[0]);
    defer { VRelease(v); }

    Str in = VStrRef(&v);
    in = StrTrimSpacesRight(in);

    Values out = ZValues(vm->zone, 2);
    isize offset = 0;
    for (; offset < in.len && in.a[offset] == ' '; offset++);
    for (; offset < in.len; ) {
        isize idx = StrIndexByte(SUBSLICE(in, offset, in.len), ' ');
        if (idx == -1) {
            ZVALUES_APPEND(vm->zone, out, VStrSlice(VReference(v), offset, in.len));
            break;
        }
        if (idx == 0) {
            offset++;
            continue;
        }
        ZVALUES_APPEND(vm->zone, out, VStrSlice(VReference(v), offset, offset + idx));
        offset += idx + 1;
    }

    vm->argstack.a[0].v = MkListFromValues(out);
    return NoError;
}

IMPLEMENT_CUSTOM(Cmd, FromSingleColumnsCmd, Empty)
    .RunStack = awkSplit,
END_IMPLEMENT
