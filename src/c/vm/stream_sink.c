// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/bytes.h"
#include "core/defer.h"
#include "core/freer.h"
#include "core/reflection.h"

#include "richtext/doc.h"
#include "vm/alloc.h"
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
    SinkDiscard(sink);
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
    sink->batch = (Values){};
    sink->batchingEnabled = false;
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
        SinkDiscard(sink);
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

    isize pos = BytesLastIndexByte(sink->pending, '\n');
    if (pos == -1) {
        return NoError;
    }

    Value str = MkStr(NULL, SUBSLICE(BytesToStr(sink->pending), 0, pos + 1));
    isize rest = sink->pending.len - pos - 1;
    if (rest > 0) {
        memmove(sink->pending.a, sink->pending.a + pos + 1, rest);
    }
    sink->pending.len = rest;
    Value2 lines = VStrSplitLines(NULL, str);
    if (sink->imp.tab->PutBatch != NULL) {
        return ICALL(sink->imp, PutBatch, lines._1);
    }
    defer { VRelease(lines._1); }
    isize len = VLen(lines._1);
    for (isize i = 0; i < len; i++) {
        Value v = VIndexTake(lines._1, i);
        Error err = AS(v, Error);
        TRY(err);
        TRY(ICALL(sink->imp, Put, v));
    }
    return NoError;
}

static Error sinkFlush(void *self) {
    Sink *sink = self;
    if (sink->pending.len == 0) {
        return NoError;
    }
    return sinkWrite(sink, (Bytes){});
}

static Error sinkFlushBatch(Sink *sink, bool force) {
    if (ZVALUES_LEN(sink->batch) == 0) {
        return NoError;
    }

    duration spent = SINCE_COARSE(sink->oldest);

    isize next = -1;
    if (spent > 10 * Millisecond) {
        next = sink->batch.cap/2;
    } else if (force) {
        next = sink->batch.cap;
    } else if (sink->batch.len < sink->batch.cap) {
        return NoError;
    } else if (spent < Millisecond) {
        next = sink->batch.cap*2;
    } else {
        next = sink->batch.cap;
    }

    if (next == -1) {
        return NoError;
    }

    Value batch = MkListFromValues(sink->batch);
    sink->batch = ZValues(NULL, CLAMP(next, (isize)2, (isize)4096) - 1);
    return ICALL(sink->imp, PutBatch, batch);
}

Error SinkFlush(Sink *sink) {
    TRY(sinkFlush(sink));
    TRY(sinkFlushBatch(sink, false));
    return NoError;
}

Error SinkFlushln(Sink *sink) {
    if (sink->imp.tab != &DirectWriterSinkImp &&
        sink->pending.len > 0 && LAST(sink->pending) != '\n'
    ) {
        BytesWrite(&sink->pending, B("\n"));
    }

    TRY(sinkFlush(sink));
    TRY(sinkFlushBatch(sink, true));
    return NoError;
}

void SinkDiscard(Sink *sink) {
    sink->pending.len = 0;
    if (sink->batch.a != NULL) {
        VRelease(MkListFromValues(sink->batch));
        sink->batch = (Values){};
    }
}

static Error sinkPutDirectWriter(Sink *sink, CONSUME Value v) {
    DirectWriter *dw = MUST_CAST(sink->imp, DirectWriterSinkImp);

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

static Error sinkBatchPut(Sink *sink, CONSUME Value v) {
    if (sink->batch.cap == 0) {
        sink->batch = ZValues(NULL, 127);
    }
    APPEND_LOCAL(sink->batch, VUnBorrow(v));
    if (ZVALUES_LEN(sink->batch) == 1) {
        sink->oldest = NOW();
    }
    return sinkFlushBatch(sink, false);
}

Error SinkBatching(Sink *sink, bool enable) {
    if (enable && sink->imp.tab->PutBatch == NULL) {
        return NoError;
    }
    sink->batchingEnabled = enable;
    if (!enable) {
        return sinkFlushBatch(sink, true);
    }
    return NoError;
}

Error SinkPut(Sink *sink, CONSUME Value v) {
    VSEEN(v, CODE_LOCATION);
    if (sink->imp.tab == &EmptySinkImp) {
        VRelease(v);
        return NoError;
    }
    if (sink->imp.tab == &DirectWriterSinkImp) {
        return sinkPutDirectWriter(sink, v);
    }

    if (unlikely(sink->pending.len > 0)) {
        Error err = SinkFlushln(sink);
        if (err.tab) {
            VRelease(v);
            return err;
        }
    }
    if (sink->batchingEnabled) {
        return sinkBatchPut(sink, v);
    }
    return ICALL(sink->imp, Put, v);
}

static Error sinkPutBatchDirectWriter(Sink *sink, CONSUME Value batch) {
    DirectWriter *dw = MUST_CAST(sink->imp, DirectWriterSinkImp);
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

Error SinkPutBatch(Sink *sink, CONSUME Value batch) {
    VSEEN(batch, CODE_LOCATION);

    if (sink->imp.tab == &EmptySinkImp || VLen(batch) == 0) {
        VRelease(batch);
        return NoError;
    }

    if (sink->imp.tab == &DirectWriterSinkImp) {
        return sinkPutBatchDirectWriter(sink, batch);
    }

    TRY(SinkFlushln(sink));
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

