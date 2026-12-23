// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/bytes.h"
#include "core/defer.h"
#include "core/freer.h"
#include "core/reflection.h"

#include "vm/alloc.h"
#include "vm/stream.h"

const Str _errTextSource = S("text source: can't switch mid value");
#define ErrTextSource MkStaticError(_errTextSource)

TYPE_INFO_FIELDS(Source)
    TIFIELD(Source, out, &BytesTI),
    TIFIELD(Source, imp, &SrcImpTI),
    TIFIELD(Source, arc, &ARCTI),
END_TYPE_INFO_FIELDS

static void srcSetEmpty(Source *src) {
    MSet(&src->current, (Value){ .type = VEnd });
    MClean(&src->batch);
    src->textSeen = 0;
    ARCFree(src->currentARC);
    src->currentARC = NULL;
}

void InitSource(Source *src) {
    *src = (Source){
        .imp = MkIface(EmptySrcImp, (Empty *)NULL),
    };
    srcSetEmpty(src);
}
void FinalizeSource(Source *src) {
    MClean(&src->current);
    MClean(&src->batch);
    free(src->buf.a);
    ARCFree(src->currentARC);
}

Source SourceSaveState(Source *src) {
    Source storage = *src;
    *src = (Source){};
    InitSource(src);
    return storage;
}

void SourceRestoreState(Source *src, Source *storage) {
    ARCFree(src->arc);
    FinalizeSource(src);
    *src = *storage;
}

static Error drSrcFetch(void *self) {
    Source *src = self;
    DirectReader dr = AS(src->current.v, DirectReader);
    assert(dr.tab);

    if (unlikely(src->buf.cap < 4096)) {
        Bytes buf = MAKE_SLICE(Bytes, src->out.len, 32 * 1024);
        if (src->out.len > 0) {
            memmove(buf.a, src->out.a, src->out.len);
        }
        free(src->buf.a);
        src->buf = buf;
    } else if (src->out.len > 0) {
        if (src->out.a != src->buf.a) {
            memmove(src->buf.a, src->out.a, src->out.len);
        }
        src->buf.len = src->out.len;
    } else {
        src->buf.len = 0;
    }
    src->out = src->buf;

    return ICALL(dr, Read, &src->out, 0);
}

IMPLEMENT_PROTO(Reader, drSrcReader, Source);
IMPLEMENT_CUSTOM(Reader, drSrcReader, Source)
    .selfTI = &SourceTI,
    .Fetch = drSrcFetch,
END_IMPLEMENT

static Error srcFetch(Source *src) {
    if (!VZero(src->batch.v) || VType(src->current.v) != VEnd) {
        return NoError;
    }

    Value out;
    ARC *arc = NULL;
    for (;;) {
        StreamItem batch = ICALL(src->imp, Next);
        if (batch.value.tag == VTIface || batch.isBatch == 0) {
            out = batch.value;
            arc = batch.arc;
            break;
        }
        isize len = VLen(batch.value);
        if (len <= 0) {
            VRelease(batch.value);
            continue;
        }
        MSet(&src->batch, batch.value);
        src->batchPos = 0;
        src->batchLen = len;
        src->textSeen = 0;
        return NoError;
    }

    TRY(AS(out, Error));
    if (out.tag == VTIface) {
        assert(IS(out, DirectReader));
        assert(src->currentARC == NULL);
        src->currentARC = arc;
    }
    MSet(&src->current, out);
    src->textSeen = 0;
    return NoError;
}

Value srcDirectReader(Zone *z, Source *src, Bytes out) {
    isize empty = out.len;
    for (;;) {
        Error err = ReaderAppendNextLine(MkIface(drSrcReader, src), &out);
        if (err.tab == NULL) {
            break;
        } else if (!ErrEq(err, ErrEOF)) {
            free(out.a);
            return PackIface(err);
        }
        // ErrEOF on the unfinished line
        FREE(err);
        srcSetEmpty(src);

        err = srcFetch(src);
        if (ErrEq(err, ErrEOF)) {
            if (out.len == empty) {
                free(out.a);
                return PackIface(ErrEOF);
            }
            break;
        } else if (err.tab) {
            free(out.a);
            return PackIface(err);
        }
        if (IS(src->current.v, DirectReader)) {
            continue;
        } else if (out.len == empty) {
            free(out.a);
            return SourceNext(z, src);
        }
    }
    return MkStrFromBytes(out);
}

T2(Value, bool) srcDirectReaderBatch(Zone *z, Source *src) {
    Bytes buf = ZBytes(z, 32 * 1024 - ValueSize);
    isize start = buf.len;
    if (src->out.len > 0) {
        BytesWrite(&buf, src->out);
    }
    if (buf.len < 1024) {
        Error err = ICALL(AS(src->current.v, DirectReader), Read, &buf, 0);
        if (ErrEq(err, ErrEOF)) {
            FREE(err);
        } else if (err.tab) {
            ZFreeAny(buf.a);
            return (T2(Value, bool)){ PackIface(err) };
        }
    }
    isize pos = StrLastIndexByte(BytesToStr(buf), '\n');
    if (pos < start) {
        return (T2(Value, bool)){
            srcDirectReader(z, src, buf),
            false
        };
    }
    src->buf.len = 0;
    BytesWrite(&src->buf, SHIFT(buf, pos + 1));
    src->out = src->buf;
    buf.len = pos + 1;
    Value v = MkStrFromBytes(buf);
    defer { VRelease(v); }

    Str str = VStrRef(&v);

    Values list = ZValues(z, 127);
    for (isize pos = 0; pos < str.len; ) {
        isize len = StrIndexByte(SHIFT(str, pos), '\n');
        if (len == -1) {
            break;
        }
        Value cur = VStrSlice(VReference(v), pos, pos + len);
        pos += len + 1;
        ZVALUES_APPEND(z, list, cur);
    }
    return (T2(Value, bool)){
        MkListFromValues(list),
        true
    };
}

static void srcAdvance(Source *src) {
    if (src->batchLen > 0) {
        src->batchPos++;
        if (src->batchPos >= src->batchLen) {
            MClean(&src->batch);
            src->batchPos = 0;
            src->batchLen = 0;
        }
    } else {
        srcSetEmpty(src);
    }
}

Value SourceNext(Zone *zone, Source *src) {
    VTRY(srcFetch(src));

    if (VZero(src->batch.v) && IS(src->current.v, DirectReader)) {
        return srcDirectReader(zone, src, ZBytes(zone, 128 - ValueSize));
    }

    Value out;
    if (!VZero(src->batch.v)) {
        out = VIndexTake(src->batch.v, src->batchPos);
        srcAdvance(src);
    } else {
        out = MTake(&src->current);
        srcSetEmpty(src);
        if (out.tag == VTIface) {
            Panicf("shouldn't return %t", UnpackIface(out));
        }
    }
    if (src->textSeen > 0) {
        if (src->out.len > src->textSeen) {
            VRelease(out);
            return PackIface(Errorf("textstream", "bad mixing of source modes"));
        }
        isize shift = src->textSeen - src->out.len;
        src->textSeen = 0;
        return VStrSlice(out, shift, VStrRef(&out).len);
    }
    return out;
}

T2(Value, bool) SourceNextBatch(Zone *zone, Source *src) {
    Error err = srcFetch(src);
    if (err.tab) {
        return (T2(Value, bool)){ PackIface(err) };
    }

    if (VZero(src->batch.v) && IS(src->current.v, DirectReader)) {
        MUST_TAIL return srcDirectReaderBatch(zone, src);
    }

    if (src->textSeen == 0 && !VZero(src->batch.v)) {
        Value batch = MTake(&src->batch);
        batch = VTypeTab(batch)->Slice(batch, MkInt(src->batchPos), MkInt(src->batchLen));
        src->batchPos = 0;
        src->batchLen = 0;
        return (T2(Value, bool)){ batch, true };
    }

    return (T2(Value, bool)){
        SourceNext(zone, src),
        false
    };
}

Value SourceNextAll(Zone *z, Source *src) {
    Values rows = ZValues(z, 128 - 1);
    for (;;) {
        // TODO: perf: batching support
        Value row = SourceNext(z, src);
        Error err = AS(row, Error);
        if (err.tab && ErrEq(err, ErrEOF)) {
            FREE(err);
            break;
        } else if (err.tab) {
            VRelease(MkListFromValues(rows));
            return PackIface(err);
        }
        APPEND(rows, row);
    }

    return MkListFromValues(rows);
}

Error NextLineAppend(Zone *z, Source *src, Bytes *buf) {
    Value v = SourceNext(z, src);
    Error err = AS(v, Error);
    if (err.tab) {
        return err;
    }

    defer { VRelease(v); }
    return VStrRawWrite(v, MkIface(BytesWriter, buf));
}

static Error textFetch(void *self);
static Error textRead(void *self, Bytes *buf) {
    Source *src = self;
    if (src->out.len == 0) {
        TRY(textFetch(src));
    }
    assert(src->out.len > 0);

    isize len = MIN(src->out.len, buf->cap - buf->len);
    FixedBytesWrite(buf, SUBSLICE(src->out, 0, len));
    src->out = SHIFT(src->out, len);
    return NoError;
}

static Error textFetch(void *self) {
    Source *src = self;
    TRY(srcFetch(src));

    DirectReader dr = AS(src->current.v, DirectReader);
    if (VZero(src->batch.v) && dr.tab) {
        isize len = src->out.len;
        Error err = drSrcFetch(src);
        if (!err.tab) {
            return NoError;
        }
        if (!ErrEq(err, ErrEOF)) {
            return err;
        }
        srcSetEmpty(src);
        if (len < src->out.len) {
            return NoError;
        }
        MUST_TAIL return textFetch(src);
    }

    // Don't call Fetch on a full-ish buffer
    assert(src->out.len < 128);

    // Grab next value
    Value v;
    if (VZero(src->batch.v)) {
        v = MBorrow(&src->current);
    } else {
        v = VIndexInt(MBorrow(&src->batch), src->batchPos);
    }
    if (!VIsStr(v)) {
        return Errorf("textsource", "type %q is not a string", VTypeName(v));
    }
    Bytes str = SHIFT(StrToBytes(VStrRef(&v)), src->textSeen);

    // forward string directly
    if (v.tag == VTStr && src->out.len <= src->textSeen && str.len > 0) {
        src->out = str;
        src->textSeen += str.len;
        return NoError;
    }

    // Shift to the beggining of the buffer
    if (src->buf.a == NULL) {
        src->buf = MAKE_SLICE(Bytes, 0, 1024);
    }
    if (src->buf.a != src->out.a) {
        if (src->out.len > 0) {
            memmove(src->buf.a, src->out.a, src->out.len);
        }
        src->out.a = src->buf.a;
    }
    src->buf.len = src->out.len;
    src->out.cap = src->buf.cap;
    if (str.len < 32) {
        FixedBytesWrite(&src->out, str);
        FixedBytesWrite(&src->out, B("\n"));
        srcAdvance(src);
        return NoError;
    } else {
        FixedBytesWrite(&src->out, SUBSLICE(str, 0, 16));
        src->textSeen += 16;
        return NoError;
    }
}

IMPLEMENT_PROTO(Reader, TextSourceReader, Source);
IMPLEMENT_CUSTOM(Reader, TextSourceReader, Source)
    .Read = textRead,
    .Fetch = textFetch,
END_IMPLEMENT

Reader SourceAsTextReader(Source *src) {
    return MkIface(TextSourceReader, src);
}
