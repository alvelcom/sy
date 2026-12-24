// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/bytes.h"
#include "core/defer.h"
#include "core/freer.h"
#include "core/reflection.h"

#include "richtext/doc.h"
#include "vm/stream.h"

TYPE_INFO_FIELDS(Sink)
    TIFIELD(Sink, pending, &BytesTI),
    TIFIELD(Sink, imp,     &SinkImpTI),
    TIFIELD(Sink, arc,     &ARCTI),
END_TYPE_INFO_FIELDS

void InitSink(Sink *sink) {
    *sink = (Sink){
        .imp = MkIface(EmptySinkImp, EMPTY),
    };
}
void FinalizeSink(Sink CONSUME *sink) {
    ARCFree(sink->arc);
    free(sink->pending.a);
    InitSink(sink);
}

Sink SinkSaveState(Sink *sink) {
    Sink storage = *sink;
    storage.pending = (Bytes){};
    if (unlikely(sink->pending.len > 0)) {
        storage.pending = MAKE_SLICE(Bytes, 0, sink->pending.len);
        FixedBytesWrite(&storage.pending, sink->pending);
    }
    sink->pending.len = 0;
    sink->imp = MkIface(EmptySinkImp, (Empty *)NULL);
    sink->arc = NULL;
    sink->dirty = false;
    return storage;
}

void SinkRestoreState(Sink *sink, Sink CONSUME *storage) {
    SinkDiscard(sink);
    ARCFree(sink->arc);
    Bytes pending = sink->pending;
    *sink = *storage;
    if (unlikely(storage->pending.len > 0)) {
        FixedBytesWrite(&pending, storage->pending);
        free(storage->pending.a);
    }
    sink->pending = pending;
}

static Error sinkWrite(void *self, Bytes data) {
    Sink *sink = self;
    if (sink->imp.tab == &EmptySinkImp) {
        sink->pending.len = 0;
        return NoError;
    }

    BytesGrow(&sink->pending, 4096);
    BytesWrite(&sink->pending, data);
    DirectWriter *dw = CAST(sink->imp, DirectWriterSinkImp);
    if (dw) {
        Error err = ICALL(*dw, Write, sink->pending, NULL);
        sink->dirty = sink->pending.len > 0 && LAST(sink->pending) != '\n';
        sink->pending.len = 0;
        return err;
    }

    data = sink->pending;
    while (data.len) {
        isize pos = BytesIndexByte(data, '\n');
        if (pos == -1) {
            break;
        }

        Bytes line = SUBSLICE(data, 0, pos);
        data = SUBSLICE(data, pos + 1, data.len);

        TRY(ICALL(sink->imp, Put, MkStr(NULL, BytesToStr(line))));
    }
    if (data.len) {
        memmove(sink->pending.a, data.a, data.len);
    }
    sink->pending.len = data.len;
    return NoError;
}

static Error sinkFlush(void *self) {
    Sink *sink = self;
    if (sink->pending.len == 0) {
        return NoError;
    }
    return sinkWrite(sink, (Bytes){});
}

Error SinkFlush(Sink *sink) {
    if (sink->pending.len == 0) {
        return NoError;
    }
    TRY(sinkWrite(sink, (Bytes){}));
    if (sink->pending.len == 0) {
        return NoError;
    }
    Value leftover = MkStr(NULL, BytesToStr(sink->pending));
    sink->pending.len = 0;
    assert(sink->imp.tab != &DirectWriterSinkImp);
    return ICALL(sink->imp, Put, leftover);
}

Error SinkFlushln(Sink *sink) {
    if (sink->pending.len == 0) {
        return NoError;
    }
    if (LAST(sink->pending) != '\n') {
        BytesWrite(&sink->pending, B("\n"));
    }
    TRY(sinkWrite(sink, (Bytes){}));
    assert(sink->pending.len == 0);
    return NoError;
}

void SinkDiscard(Sink *sink) {
    sink->pending.len = 0;
}

Error SinkPut(Sink *sink, CONSUME Value v) {
    VSEEN(v, CODE_LOCATION);

    if (sink->imp.tab == &EmptySinkImp) {
        VRelease(v);
        return NoError;
    }
    DirectWriter *dw = CAST(sink->imp, DirectWriterSinkImp);
    if (!dw) {
        TRY(SinkFlush(sink));
        return ICALL(sink->imp, Put, v);
    }

    if (sink->pending.cap < 4096) {
        BytesGrow(&sink->pending, 32 * 1024);
    }

    struct BufferedWriter bw = { sink->pending, *dw };
    Writer w = MkIface(BufferedWriter, &bw);
    defer {
        BufferedWriterFlusher.Free(&bw);
        sink->pending = bw.buf;
        VRelease(v);
    }

    if (sink->dirty) {
        TRY(FPutLit("\n", w));
        sink->dirty = false;
    }

    if (VIsSingleLineStr(v) || !RichBlockSupports(w)) {
        return VTermWriteln(v, w);
    } else {
        RichBlock block = NewRichBlock(w);
        return ERR_JOIN(
            VTermPretty(v, block),
            EndRichBlock(w, block)
        );
    }
}

Error SinkPutBatch(Sink *sink, CONSUME Value batch) {
    VSEEN(batch, CODE_LOCATION);

    if (sink->imp.tab == &EmptySinkImp || VLen(batch) == 0) {
        VRelease(batch);
        return NoError;
    }

    DirectWriter *dw = CAST(sink->imp, DirectWriterSinkImp);
    if (!dw) {
        TRY(SinkFlush(sink));
        if (sink->imp.tab->PutBatch != NULL) {
            return ICALL(sink->imp, PutBatch, batch);
        }
        defer { VRelease(batch); }
        isize len = VLen(batch);
        for (isize i = 0; i < len; i++) {
            Value v = VIndexTake(batch, i);
            Error err = AS(v, Error);
            TRY(err);
            TRY(ICALL(sink->imp, Put, v));
        }
        return NoError;
    }

    struct BufferedWriter bw = { sink->pending, *dw };
    Writer w = MkIface(BufferedWriter, &bw);
    defer {
        BufferedWriterFlusher.Free(&bw);
        sink->pending = bw.buf;
        VRelease(batch);
    }

    if (sink->dirty) {
        TRY(FPutLit("\n", w));
        sink->dirty = false;
    }

    Value borrowed = VBorrow(batch);
    isize len = VLen(batch);
    if (RichBlockSupports(w)) {
        RichBlock block = NewRichBlock(w);

        Error err = {};
        for (isize i = 0; i < len; i++) {
            Value v = VIndexInt(borrowed, i);
            err = VTermPretty(v, block);
            if (err.tab) {
                break;
            }
        }
        return ErrJoin(err, EndRichBlock(w, block));
    } else {
        for (isize i = 0; i < len; i++) {
            Value v = VIndexInt(borrowed, i);
            TRY(VTermWrite(v, w));
            TRY(FPutLit("\n", w));
        }
        return NoError;
    }
}

Error SinkPutDoc(Sink *sink, Doc doc) {
    if (sink->imp.tab == &EmptySinkImp) {
        return NoError;
    }

    DirectWriter *dw = CAST(sink->imp, DirectWriterSinkImp);
    if (!dw) {
        Writer w = MkIface(SinkWriter, sink);
        RichBlock block = NewRichBlock(w);
        return JOIN_ERRORS(
            ICALL(doc, Dump, block),
            EndRichBlock(w, block)
        );
    }
    struct BufferedWriter bw = { sink->pending, *dw };
    Writer w = MkIface(BufferedWriter, &bw);
    defer {
        BufferedWriterFlusher.Free(&bw);
        sink->pending = bw.buf;
    }

    if (sink->dirty) {
        TRY(FPutLit("\n", w));
        sink->dirty = false;
    }

    RichBlock block = NewRichBlock(w);
    return JOIN_ERRORS(
        ICALL(doc, Dump, block),
        EndRichBlock(w, block)
    );
}


bool SinkCanPutReader(Sink *sink) {
    return sink->imp.tab->PutReader != NULL;
}

Error SinkPutReader(Sink *sink, DirectReader r, ARC *arc) {
    return ICALL(sink->imp, PutReader, r, arc);
}

IMPLEMENT(Writer, Sink)
    .Write = sinkWrite,
    .Flush = sinkFlush,
END_IMPLEMENT

