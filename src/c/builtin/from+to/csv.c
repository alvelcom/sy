// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/buffered_io.h"
#include "core/bufread.h"

#include "vm/command.h"
#include "vm/linebuilder.h"
#include "vm/sourcereader.h"
#include "vm/tablebuilder.h"
#include "vm/type_error.h"

Value colonCSV(Zone *z, CONSUME Value in) {
    if (VIsMap(in) || VType(in) == VList) {
        return in;
    }

    defer { VRelease(in); }
    if (!VIsStr(in)) {
        return PackIface(Errorf("semver", "can't parse %s, expected a string", VTypeName(in)));
    }

    Reader r = MkIface(StrReader, &(struct StrReader){ VStrRef(&in) });
    Bytes buf = {};
    Values out = ZValues(z, 16);
    defer { ZFreeAny(buf.a); };

    Error err = {};
    for (;;) {
        char c = ReaderPeekChar(r, &err);
        if (err.tab) {
            if (ErrEq(err, ErrEOF)) {
                APPEND(out, MkEmptyStr);
            }
            break;
        }
        buf.len = 0;
        Bytes cell = {};
        if (c == '\"') {
            READER_ADVANCE(r, 1);
            for (;;) {
                cell = ReadTillByte(r, '"', &buf, &err);
                if (err.tab && ErrEq(err, ErrEOF)) {
                    ZFreeAny(out.a);
                    return PackIface(Errorf(
                        "csv", "CSV cell starting with %yq is not closed", cell
                    ));
                } else if (err.tab) {
                    ZFreeAny(out.a);
                    return PackIface(err);
                }

                READER_ADVANCE(r, 1);
                if (unlikely(r.self->len == 0 && buf.len == 0)) {
                    BytesWrite(&buf, cell);
                    cell = buf;
                    err = ICALL(r, Fetch);
                    if (err.tab) {
                        break;
                    }
                }
                if (r.self->len == 0 || '"' != r.self->a[0]) {
                    // it's not a quote, end of this cell
                    break;
                }
                if (buf.len == 0) {
                    // BRHeadReadTill doesn't have to use buffer, if possible,
                    // it returns string slice right from Readers's Peek.
                    BytesWrite(&buf, cell);
                }
                READER_ADVANCE(r, 1);
                APPEND(buf, '"');
            }
        } else {
            cell = ReadTillAnyByte3(r, ',', '\n', '\r', &buf, &err);
            if (err.tab && !ErrEq(err, ErrEOF)) {
                ZFreeAny(out.a);
                return PackIface(err);
            }
        }
        Value tmp = MkStr(z, BytesToStr(cell));
        APPEND(out, tmp);

        c = ReaderPeekChar(r, &err);
        if (err.tab) {
            break;
        }
        if (c == ',') {
            READER_ADVANCE(r, 1);
            continue;
        }
        if (c == '\r') {
            READER_ADVANCE(r, 1);
            c = ReaderPeekChar(r, &err);
            if (c != '\n') {
                FREE(err);
                ZFreeAny(out.a);
                return PackIface(Errorf("csv", "expected \\n after \\r"));
            }
            /* fallthrough, kinda */
        }
        if (c == '\n') {
            READER_ADVANCE(r, 1);
            break;
        }
    }
    if (err.tab && !ErrEq(err, ErrEOF)) {
        ZFreeAny(out.a);
        return PackIface(err);
    }
    FREE(err);
    return MkListFromValues(out);
}

static Error fromSingleRunStack(void *, VM *vm, i32 inLen) {
    assert(inLen == 1);
    assert(vm->argstack.len == 1);
    Value out = colonCSV(vm->zone, MTake(&IDX(vm->argstack, 0)));
    Error err = AS(out, Error);
    if (err.tab) {
        VMArgsRestore(vm);
        return err;
    }

    vm->argstack.a[0].v = out;
    return NoError;
}

IMPLEMENT_CUSTOM(Cmd, FromSingleCSVCmd, Empty)
    .RunStack = fromSingleRunStack,
END_IMPLEMENT


static Error __attribute__((noinline)) fromCSVInner(
    Value type, Reader r, TableBuilder *tb
) {
    Bytes buf = { aligned_alloc(32, 128), 0, 128 };
    defer { free(buf.a); }

    Error err = {};
    for (;;) {
        buf.len = 0;
        Bytes cell;
        Bytes readerSpace = { r.self->a, 0, r.self->len };

        switch (ReaderPeekChar(r, &err)) {
        case 0: 
            return err;

        // a quoted cell, replace all "" with "
        case '"': 
            READER_ADVANCE(r, 1);
            for (;;) {
                cell = ReadTillByte(r, '"', &buf, &err);
                if (err.tab) {
                    if (ErrEq(err, ErrEOF)) {
                        err = MkStaticError("the last cell has no closing \"");
                    }
                    return err;
                }

                // skip " and decide on the next char
                READER_ADVANCE(r, 1);
                if (unlikely(r.self->len == 0 && buf.len == 0)) {
                    BytesWrite(&buf, cell);
                    cell = buf;
                    err = ICALL(r, Fetch);
                    if (err.tab) {
                        break;
                    }
                }
                if (likely('"' != r.self->a[0])) {
                    // it's not a quote, hence we've found the end of a cell
                    break;
                }
                if (buf.len == 0) {
                    // BRHeadReadTill doesn't have to use buffer, if possible,
                    // it returns string slice right from Readers's Peek.
                    BytesWrite(&buf, cell);
                }
                READER_ADVANCE(r, 1);
                APPEND(buf, '"');
            }
            break;

        // a normal cell
        default:
            cell = ReadTillAnyByte3(r, ',', '\r', '\n', &buf, &err);
            break;
        }

        Bytes fetchRange = { cell.a, ValueSize };
        if (cell.len <= IStrMaxLen && (
            BytesInsideOf(readerSpace, fetchRange) || BytesInsideOf(buf, fetchRange)
        )) {
            TBAppend(tb, MkStrFast(BytesToStr(cell)));
        } else {
            TBAppendStr(tb, BytesToStr(cell));
        }

        if (unlikely(err.tab)) {
            return err;
        }
        
        char c = ReaderPeekChar(r, &err);
        switch (c) { 
        case ',':
            READER_ADVANCE(r, 1);
            continue;

        case '\r':
            READER_ADVANCE(r, 1);
            if ('\n' != ReaderPeekChar(r, &err)) {
                FREE(err);
                return Errorf("csv", "expected \\n after \\r");
            }
            /* fallthrough */
        case '\n':
            READER_ADVANCE(r, 1);
            TRY(TBRow(tb));
            break;

        case 0:
            return err;

        default:
            return Errorf(
                "csv",
                "unexpected byte '%c' (0x02X) in %yq,"
                "after a quoted cell, expected ',' or a newline",
                c, c, SLICE_TRUNCATE(*r.self, 30)
            );
        }
    }
    return err;
}

static Error fromCSV(Zone *z, Value type, Reader r, Sink *out) {
    TableBuilder tb;
    TBInit(&tb, z, type, out);
    Error err = fromCSVInner(type, r, &tb);
    return ErrJoin(ErrSkip(err, ErrEnough), TBFlush(&tb));
}

static Value csvRecordType(Zone *z, Source *in) {
    Value hdr = SourceNext(z, in);
    if (AS(hdr, Error).tab) {
        return hdr;
    }

    hdr = colonCSV(z, hdr);
    if (AS(hdr, Error).tab) {
        return hdr;
    }
    defer { VRelease(hdr); }

    if (hdr.tag != VTList) {
        return PackIface(Errorf(
            "csv", "bad CSV header: expected list, got %s",
            VTypeName(hdr)
        ));
    }

    return MkRecordType(z, VListValues(hdr));
}

static Error fromRun(void *self, VM *vm) {
    VMArgsRestore(vm);

    Value type = csvRecordType(vm->zone, &vm->in);
    if (AS(type, Error).tab) {
        return AS(type, Error);
    }
    defer { VRelease(type); }

    struct SourceReader sr;
    InitSourceReader(&sr, LOCAL(Bytes, 128), &vm->in);
    defer { FinalizeSourceReader(&sr); }
    Reader r = MkIface(SourceReader, &sr);

    for (;;) {
        Error err = fromCSV(vm->zone, type, r, &vm->out);
        if (err.tab) {
            return ErrSkip(err, ErrEOF);
        }
    }

    return NoError;
}

IMPLEMENT_CUSTOM(Cmd, FromCSVCmd, Empty)
    .Run = fromRun,
END_IMPLEMENT

static Error escapeQuoteWrite(void *self, Bytes data, isize *written) {
    Writer *w = self;
    while (data.len > 0) {
        isize j = StrIndexByte(BytesToStr(data), '"');
        if (j == -1) {
            return ICALL(*w, Write, data);
        }
        TRY(ICALL(*w, Write, SUBSLICE(data, 0, j + 1)));
        TRY(ICALL(*w, Write, B("\"")));
        data = SHIFT(data, j + 1);
    }
    return NoError;
}

struct csvFormatter {
    Writer w;
    bool notFirst;
};

static Error csvIterate(void *self, CONSUME Value v) {
    struct csvFormatter *state = self;
    Writer w = state->w;
    if (state->notFirst) {
        FPutLit(",\"", w);
    } else {
        FPutLit("\"", w);
        state->notFirst = true;
    }

    defer { VRelease(v); }
    struct BufferedWriter bufWriter = {
        .buf = LOCAL(Bytes, 64),
        .w = MkFunc(DirectWriter, escapeQuoteWrite, &w),
    };
    Writer wEscaped = MkIface(BufferedWriter, &bufWriter);
    TRY(VStrRawWrite(v, wEscaped));
    TRY(ICALL(wEscaped, Flush));
    TRY(FPutLit("\"", w));
    return NoError;
}

IMPLEMENT_PROTO(ValueIterator, csvIterator, struct csvFormatter);
IMPLEMENT_CUSTOM(ValueIterator, csvIterator, struct csvFormatter)
    .Iterate = csvIterate,
END_IMPLEMENT

static Error toSingleRunStack(void *, VM *vm, i32 inLen) {
    assert(inLen == 1);
    assert(vm->argstack.len == 1);

    Value in = MTake(&vm->argstack.a[0]);
    if (!VIsMap(in) && VType(in) != VList) {
        VMArgsRestore(vm);
        Error err = MkVMError(vm, "can't convert ", VTypeName(in), " to CSV");
        VRelease(in);
        return err;
    }

    Bytes buf = ZBytes(vm->zone, 128 - ValueSize);
    struct csvFormatter formatter = { MkIface(BytesWriter, &buf) };
    VIterate(in, MkIface(csvIterator, &formatter));
    vm->argstack.a[0].v = MkStrFromBytes(buf);
    return NoError;
}

IMPLEMENT_CUSTOM(Cmd, ToSingleCSVCmd, Empty)
    .RunStack = toSingleRunStack,
END_IMPLEMENT

static Error printHdr(Values columns, Writer w) {
    struct BufferedWriter bufWriter = {
        .buf = LOCAL(Bytes, 64),
        .w = MkFunc(DirectWriter, escapeQuoteWrite, &w),
    };
    Writer wEscaped = MkIface(BufferedWriter, &bufWriter);

    FPutLit("\"", w);
    for (i32 i = 0; i < columns.len; i++) {
        if (i) {
            FPutLit("\",\"", w);
        }

        TRY(VStrRawWrite(columns.a[i], wEscaped));
        TRY(ICALL(wEscaped, Flush));
    }
    FPutLit("\"", w);

    return FPutLit("\n", w);
}

static Error printRow(Values columns, Value row, Writer w) {
    char buf[64];
    struct BufferedWriter bufWriter = {
        .buf = { buf, 0, sizeof(buf) },
        .w = MkFunc(DirectWriter, escapeQuoteWrite, &w),
    };
    Writer wEscaped = MkIface(BufferedWriter, &bufWriter);

    row = VBorrow(row);

    FPutLit("\"", w);
    for (i32 i = 0; i < columns.len; i++) {
        Value cell = VTypeTab(row)->Index(row, columns.a[i]);

        if (i) {
            FPutLit("\",\"", w);
        }

        TRY(VStrRawWrite(cell, wEscaped));
        TRY(ICALL(wEscaped, Flush));
    }
    FPutLit("\"", w);

    return FPutLit("\n", w);
}

static Error toCSV(void *, VM *vm) {
    defer { VMArgsRestore(vm); }

    Value row = SourceNext(vm->zone, &vm->in);
    if (IS(row, Error)) {
        return AS(row, Error);
    }
    defer { VRelease(row); }
    Value keys = MapKeys(vm->zone, VBorrow(row));
    defer { VRelease(keys); }
    Values columns = VListValues(keys);

    Value rows = SourceNextAll(vm->zone, &vm->in);
    if (IS(rows, Error)) {
        return AS(rows, Error);
    }
    defer { VRelease(rows); }
    Values rows_ = VListValues(rows);

    Writer w = MkIface(SinkWriter, &vm->out);
    defer { WriterFlush(w); }

    TRY(printHdr(columns, w));
    TRY(printRow(columns, row, w));
    for (i32 i = 0; i < rows_.len; i++) {
        TRY(printRow(columns, rows_.a[i], w));
    }

    return NoError;
}

IMPLEMENT_CUSTOM(Cmd, ToCSVCmd, Empty)
    .Run = toCSV
END_IMPLEMENT
