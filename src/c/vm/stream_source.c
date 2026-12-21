// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/bytes.h"
#include "core/defer.h"
#include "core/freer.h"
#include "core/reflection.h"

#include "vm/alloc.h"
#include "vm/stream.h"

TYPE_INFO_FIELDS(Source)
    TIFIELD(Source, out, &BytesTI),
    TIFIELD(Source, imp, &SrcImpTI),
    TIFIELD(Source, arc, &ARCTI),
END_TYPE_INFO_FIELDS

static void srcSetEmpty(Source *src) {
    MSet(&src->current, (Value){ .type = VEnd });
}

void InitSource(Source *src) {
    *src = (Source){
        .imp = MkIface(EmptySrcImp, (Empty *)NULL),
    };
    srcSetEmpty(src);
}
void FinalizeSource(Source *src) {
    MClean(&src->current);
    free(src->buf.a);
}

Source SourceSaveState(Source *src) {
    Source storage = {};
    storage.imp = src->imp;
    storage.arc = src->arc;
    if (src->out.len > 0) {
        storage.out = src->out;
        storage.buf = src->buf;
        src->out = (Bytes){};
        src->buf = (Bytes){};
    }
    src->imp = MkIface(EmptySrcImp, (Empty *)NULL);
    src->arc = NULL;
    srcSetEmpty(src);
    return storage;
}

void SourceRestoreState(Source *src, Source *storage) {
    ARCFree(src->arc);
    src->imp = storage->imp;
    src->arc = storage->arc;
    src->out = (Bytes){}; // discard read but not used input
    if (storage->buf.a != NULL) {
        free(src->buf.a);
        src->buf = storage->buf;
        src->out = storage->out;
    }
}

static Error drSrcFetch(void *self) {
    Source *src = self;
    DirectReader dr = AS(src->current.v, DirectReader);
    assert(dr.tab);

    if (src->out.len > 0) {
        if (src->out.a != src->buf.a) {
            memmove(src->buf.a, src->out.a, src->out.len);
        }
        src->buf.len = src->out.len;
    } else if (src->buf.a == NULL) {
        src->buf = MAKE_SLICE(Bytes, 0, 32 * 1024);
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
    Value out;
    if (src->imp.tab->NextBatch == NULL) {
        out = ICALL(src->imp, Next);
    } else for (;;) {
        T2(Value, bool) batch = ICALL(src->imp, NextBatch);
        if (!batch._2) {
            out = batch._1;
            break;
        }
        isize len = VLen(batch._1);
        if (len <= 0) {
            VRelease(batch._1);
            continue;
        }
        MSet(&src->current, batch._1);
        src->batchPos = 0;
        src->batchLen = len;
        return NoError;
    }

    TRY(AS(out, Error));
    if (out.tag == VTIface) {
        assert(IS(out, DirectReader));
    }
    MSet(&src->current, out);
    return NoError;
}

Value srcDirectReader(Zone *z, Source *src) {
    Bytes out = ZBytes(z, 128 - ValueSize);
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
            MUST_TAIL return SourceNext(z, src);
        }
    }
    return MkStrFromBytes(out);
}

Value SourceNext(Zone *zone, Source *src) {
    if (VType(src->current.v) == VEnd) {
        VTRY(srcFetch(src));
    }

    if (IS(src->current.v, DirectReader)) {
        MUST_TAIL return srcDirectReader(zone, src);
    } else if (src->batchPos < src->batchLen) {
        Value out = VIndexTake(src->current.v, src->batchPos);
        src->batchPos++;
        if (src->batchPos >= src->batchLen) {
            srcSetEmpty(src);
            src->batchPos = 0;
            src->batchLen = 0;
        }
        return out;
    } else {
        Value out = MTake(&src->current);
        srcSetEmpty(src);
        if (out.tag == VTIface) {
            Panicf("shouldn't return %t", UnpackIface(out));
        }
        return out;
    }
}

T2(Value, bool) SourceNextBatch(Zone *zone, Source *src) {
    if (VType(src->current.v) == VEnd) {
        Error err = srcFetch(src);
        if (err.tab) {
            return (T2(Value, bool)){ PackIface(err) };
        }
    }

    if (src->batchPos < src->batchLen) {
        Value batch = MTake(&src->current);
        srcSetEmpty(src);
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


