// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <stdio.h>
#include <unistd.h>

#include "core/bytes.h"
#include "core/defer.h"
#include "core/freer.h"
#include "core/reflection.h"

#include "richtext/doc.h"
#include "vm/alloc.h"
#include "vm/stream.h"

TYPE_INFO_IFACE(SinkImp);
TYPE_INFO_IFACE(Source);

/*
 * General sink functions
 */

TYPE_INFO_FIELDS(Sink)
    TIFIELD(Sink, pending, &BytesTI),
    TIFIELD(Sink, imp,     &SinkImpTI),
    TIFIELD(Sink, arc,     &ARCTI),
END_TYPE_INFO_FIELDS

static Error sinkWrite(void *self, Bytes data) {
    Sink *sink = self;
    if (sink->imp.tab == &EmptySinkImp) {
        sink->pending.len = 0;
        return NoError;
    }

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
    if (sink->imp.tab == &EmptySinkImp) {
        VRelease(v);
        return NoError;
    }
    DirectWriter *dw = CAST(sink->imp, DirectWriterSinkImp);
    if (!dw) {
        TRY(SinkFlush(sink));
        return ICALL(sink->imp, Put, v);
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

Error SinkPutReader(Sink *sink, Reader r, Freer f) {
    return ICALL(sink->imp, PutReader, r, f);
}

void SinkSaveState(Sink *sink, Sink *storage) {
    storage->imp = sink->imp;
    storage->arc = sink->arc;
    storage->dirty = sink->dirty;
    sink->imp = MkIface(EmptySinkImp, (Empty *)NULL);
    sink->arc = NULL;
    sink->dirty = false;
}

void SinkRestoreState(Sink *sink, Sink *storage) {
    assert(sink->pending.len == 0);
    if (storage->pending.len) {
        BytesWrite(&sink->pending, storage->pending);
        free(storage->pending.a);
    }
    sink->imp = storage->imp;
    sink->arc = storage->arc;
    sink->dirty = storage->dirty;
}

IMPLEMENT(Writer, Sink)
    .Write = sinkWrite,
    .Flush = sinkFlush,
END_IMPLEMENT

/*
 * Pipe
 */

Pipe InitPipe(u32 size, PipeItem ring[size], Freer onFullClose) {
    assert(size > 0);
    assert(__builtin_popcount(size) == 1); // make sure size is a power of 2

    return (Pipe){
        .ring = ring,
        .n    = size,
        .onFullClose = onFullClose,
    };
}

static void freePipeItem(PipeItem item) {
    Reader br = AS(item.v, Reader);
    if (br.tab) {
        FREE(item.freer);
    } else {
        VRelease(item.v);
    }
}

static Error push(Pipe *pipe, PipeItem item) {
    NSyncMuLock(&pipe->lock);
    defer { NSyncMuUnlock(&pipe->lock); }

    u32 w;  
    for (u32 i = 0; ; i++) {
        if (pipe->readClosed) {
            freePipeItem(item);
            return ErrEnough;
        }

        w = Atomic(load_n, Relaxed, &pipe->w);
        u32 r = Atomic(load_n, Acquire, &pipe->r);
        if (w != r + pipe->n) {
            break;
        }

        if (IsThreadCanceled()) {
            freePipeItem(item);
            return ErrInterrupted;
        }

        if (i < 64) {
            AtomicYield();
            continue;
        }
        NSyncCVWait(&pipe->canWrite, &pipe->lock, ThreadStopNote());
    }

    u32 idx = w % pipe->n;
    pipe->ring[idx] = item;

    Atomic(store_n, Release, &pipe->w, w + 1);
    NSyncCVBroadcast(&pipe->canRead);
    return NoError;
}

static Error pipePutValue(void *self, CONSUME Value v) {
    VSEEN(v, CODE_LOCATION);
    return push(self, (PipeItem){ .v = v, .isBatch = false });
}

static Error pipePutReader(void *self, Reader r, Freer f) {
    return push(self, (PipeItem){ .v = PackIface(r), .freer = f });
}

static Error pipePutBatch(void *self, CONSUME Value v) {
    VSEEN(v, CODE_LOCATION);
    return push(self, (PipeItem){ .v = v, .isBatch = true });
}

static Value next(void *self) {
    Pipe *pipe = self;
    assert(pipe);

    NSyncMuLock(&pipe->lock);

    u32 r;
    for (u32 i = 0; ; i++) {
        if (IsThreadCanceled()) {
            NSyncMuUnlock(&pipe->lock);
            return PackIface(ErrInterrupted);
        }

        r     = Atomic(load_n, Relaxed, &pipe->r);
        u32 w = Atomic(load_n, Acquire, &pipe->w);
        if (w != r) {
            break;
        }

        if (i < 64) {
            AtomicYield();
            continue;
        }

        if (pipe->writeClosed) {
            NSyncMuUnlock(&pipe->lock);
            return PackIface(ErrEOF);
        }

        NSyncCVWait(&pipe->canRead, &pipe->lock, ThreadStopNote());
    }

    bool repeat = false;
    u32 idx = r % pipe->n;
    PipeItem item = pipe->ring[idx];
    Reader rd = AS(item.v, Reader);
    if (rd.tab) {
        if (rd.self->len == 0) {
            FREE(ICALL(rd, Fetch));
        }
        if (rd.self->len > 0) {
            NSyncMuUnlock(&pipe->lock);
            return item.v;
        }
        FREE(item.freer);
        repeat = true;
    } else if (item.isBatch) {
        i64 len = VLen(item.v);
        if (len) {
            Value row = VIndexTake(item.v, 0);
            Value rest = VSubSlice(item.v, 1, len);
            Error err = AS(rest, Error);
            if (unlikely(err.tab)) {
                Panicf("can't take a bite from a batch: %w", err);
            }
            pipe->ring[idx].v = rest;
            NSyncMuUnlock(&pipe->lock);
            return row;
        }
        VRelease(item.v);
        repeat = true;
    }

    pipe->ring[idx] = (PipeItem){};
    Atomic(store_n, Release, &pipe->r, r + 1);
    NSyncMuUnlock(&pipe->lock);
    NSyncCVBroadcast(&pipe->canWrite);

    if (repeat) {
        return next(self);
    }
    return item.v;
}

static T2(Value, bool) nextBatch(void *self) {
    Pipe *pipe = self;
    assert(pipe);

    NSyncMuLock(&pipe->lock);

    u32 r, w;
    for (u32 i = 0; ; i++) {
        if (IsThreadCanceled()) {
            NSyncMuUnlock(&pipe->lock);
            return (T2(Value, bool)){ PackIface(ErrInterrupted) };
        }

        r = Atomic(load_n, Relaxed, &pipe->r);
        w = Atomic(load_n, Acquire, &pipe->w);
        if (w != r) {
            break;
        }

        if (i < 64) {
            AtomicYield();
            continue;
        }

        if (pipe->writeClosed) {
            NSyncMuUnlock(&pipe->lock);
            return (T2(Value, bool)){ PackIface(ErrEOF), false };
        }

        NSyncCVWait(&pipe->canRead, &pipe->lock, ThreadStopNote());
    }

    bool repeat = false;
    u32 idx = r % pipe->n;
    PipeItem item = pipe->ring[idx];
    Reader rd = AS(item.v, Reader);
    if (rd.tab) {
        if (rd.self->len == 0) {
            FREE(ICALL(rd, Fetch));
        }
        if (rd.self->len > 0) {
            NSyncMuUnlock(&pipe->lock);
            return (T2(Value, bool)){ item.v, false };
        }
        FREE(item.freer);
        repeat = true;
    }

    pipe->ring[idx] = (PipeItem){};
    Atomic(store_n, Release, &pipe->r, r + 1);
    NSyncMuUnlock(&pipe->lock);
    NSyncCVBroadcast(&pipe->canWrite);

    if (repeat) {
        return nextBatch(self);
    }

    return (T2(Value, bool)){ item.v, item.isBatch };
}

static void pipeFree(void *self) {
    Pipe *pipe = self;

    NSyncMuLock(&pipe->lock);
    Freer onFullClose = pipe->onFullClose;
    NSyncMuUnlock(&pipe->lock);

    FREE(onFullClose);
}

static void pipeWriteClose(void *self) {
    Pipe *pipe = self;
    bool readClosed;
    {
        NSyncMuLock(&pipe->lock);
        defer { NSyncMuUnlock(&pipe->lock); }

        if (pipe->writeClosed) {
            Panicf("pipe: writing end is already closed");
        }
        pipe->writeClosed = true;
        readClosed = pipe->readClosed;
    }
    NSyncCVBroadcast(&pipe->canWrite);
    NSyncCVBroadcast(&pipe->canRead);

    if (readClosed) {
        pipeFree(pipe);
    }
}

static void pipeReadClose(void *self) {
    Pipe *pipe = self;
    bool writeClosed;
    {
        NSyncMuLock(&pipe->lock);
        defer { NSyncMuUnlock(&pipe->lock); }

        if (pipe->readClosed) {
            Panicf("pipe: reading end is already closed");
        }
        pipe->readClosed = true;
        writeClosed = pipe->writeClosed;

        for (u32 i = pipe->r; i != pipe->w; i++) {
            u32 idx = i % pipe->n;
            freePipeItem(pipe->ring[idx]);
            pipe->ring[idx] = (PipeItem){};
        }
    }
    NSyncCVBroadcast(&pipe->canWrite);
    NSyncCVBroadcast(&pipe->canRead);

    if (writeClosed) {
        pipeFree(pipe);
    }
}

Error pipeItemFormat(void *ptr, struct Format fmt, Writer w) {
    PipeItem *item = ptr;

    Reader br = AS(item->v, Reader);
    if (br.tab) {
        return FPrintf(w, "{%v, .freer = %v}", br, item->freer);
    } else {
        return FPrintf(w, "{%v, .isBatch = %d}",
            MkIface(ValueFormatter, &item->v), item->isBatch);
    }
}

TYPE_INFO(PipeItem, .Format = pipeItemFormat);

TYPE_INFO_FIELDS(Pipe)
    TIFIELD(Pipe, ring,   &PipeItemTI, .deref=true, .array=true, .arraySizeU32=offsetof(Pipe, n)),
    TIFIELD(Pipe, n, &u32TI),
    TIFIELD(Pipe, r, &u32TI),
    TIFIELD(Pipe, w, &u32TI),
    TIFIELD(Pipe, lock,     &NSyncMuPtrTI),
    TIFIELD(Pipe, canRead,  &NSyncCVPtrTI),
    TIFIELD(Pipe, canWrite, &NSyncCVPtrTI),
END_TYPE_INFO_FIELDS

IMPLEMENT(Source, Pipe)
    .Next = next,
    .NextBatch = nextBatch,
END_IMPLEMENT

IMPLEMENT(SinkImp, Pipe)
    .Put       = pipePutValue,
    .PutReader = pipePutReader,
    .PutBatch  = pipePutBatch,
END_IMPLEMENT

IMPLEMENT(Freer, Pipe)
    .Free = pipeFree,
END_IMPLEMENT

IMPLEMENT_CUSTOM(Freer,  PipeWriteCloser, Pipe)
    .selfTI = &PipeTI,
    .Free = pipeWriteClose,
END_IMPLEMENT

IMPLEMENT_CUSTOM(Freer,  PipeReadCloser, Pipe)
    .selfTI = &PipeTI,
    .Free = pipeReadClose,
END_IMPLEMENT

/*
 * DirectWriter-based sink
 */

static Error writerPutValue(void *self, CONSUME Value v) {
    Panicf("not reachable");
}

IMPLEMENT(SinkImp, DirectWriter)
    .Put = writerPutValue,
END_IMPLEMENT

/*
 * Reader-based source
 */

static Value bufReaderNext(void *self) {
    Reader *r = self;
    if (r->self->len == 0) {
        Error err = ICALL(*r, Fetch);
        if (err.tab) {
            return PackIface(err);
        }
    }
    return PackIface(*r);
}

IMPLEMENT(Source, Reader)
    .Next = bufReaderNext,
END_IMPLEMENT

/*
 * Box
 */

static Value boxNext(void *self) {
    Box *box = self;
    NSyncMuLock(&box->lock);
    defer { NSyncMuUnlock(&box->lock); }

    if (box->used) {
        return PackIface(ErrEOF);
    }

    box->used = true;
    return MTake(&box->m);
}

static Error boxPut(void *self, CONSUME Value v) {
    Box *box = self;
    NSyncMuLock(&box->lock);
    defer { NSyncMuUnlock(&box->lock); }

    VSEEN(v, CODE_LOCATION);

    if (box->used) {
        VRelease(v);
        box->overflow = true;
        return ErrEnough;
    }
    box->m.v = v;
    box->used = true;
    return NoError;
}

Value BoxFinalize(Box *box) {
    if (!box->used && VZero(box->m.v)) {
        return PackIface(ErrEOF);
    }
    if (box->overflow) {
        return PackIface(ErrEnough);
    }
    return MTake(&box->m);
}

TYPE_INFO_FIELDS(Box)
    TIFIELD(Box, m,    &ValueTI),
    TIFIELD(Box, used, &boolTI),
    TIFIELD(Box, lock, &NSyncMuPtrTI),
END_TYPE_INFO_FIELDS

IMPLEMENT(Source, Box)
    .Next = boxNext,
END_IMPLEMENT

IMPLEMENT(SinkImp, Box)
    .Put = boxPut,
END_IMPLEMENT

/*
 * Capture Sink
 */

static Error capturePut(void *self, CONSUME Value v) {
    Capture *c = self;
    NSyncMuLock(&c->lock);
    defer { NSyncMuUnlock(&c->lock); }

    VSEEN(v, CODE_LOCATION);

    if (c->closed) {
        VRelease(v);
        return ErrEOF;
    }

    APPEND(c->ex, (MemValue){ v });
    return NoError;
}

static Error capturePutBatch(void *self, CONSUME Value batch) {
    Capture *c = self;
    NSyncMuLock(&c->lock);
    defer { NSyncMuUnlock(&c->lock); }

    VSEEN(batch, CODE_LOCATION);

    if (c->closed) {
        VRelease(batch);
        return ErrEOF;
    }

    APPEND(c->ex, (MemValue){{ .type = VExpand }});
    APPEND(c->ex, (MemValue){ VUnBorrow(batch) });
    return NoError;
}

void captureFree(void *self) {
    Capture *c = self;
    free(c->ex.a);
}

ExValues CaptureClose(Capture *c) {
    NSyncMuLock(&c->lock);
    defer { NSyncMuUnlock(&c->lock); }

    assert(c->closed == false);
    c->closed = true;
    return c->ex;
}

TYPE_INFO_FIELDS(Capture)
    TIFIELD(Capture, ex, &ExValuesTI),
END_TYPE_INFO_FIELDS

IMPLEMENT(SinkImp, Capture)
    .Put      = capturePut,
    .PutBatch = capturePutBatch,
END_IMPLEMENT

IMPLEMENT(Freer, Capture)
    .Free = captureFree,
END_IMPLEMENT

/*
 * Empty source and sink
 */
static Value emptyNext(void *self) {
    return PackIface(ErrEOF);
}
static Error emptyPut(void *self, CONSUME Value v) {
    VRelease(v);
    return NoError;
}

IMPLEMENT(Source, Empty)
    .Next = emptyNext,
END_IMPLEMENT
IMPLEMENT(SinkImp, Empty)
    .Put      = emptyPut,
    .PutBatch = emptyPut,
END_IMPLEMENT

Value NextLine(Zone *zone, Source src) {
    Value v = ICALL(src, Next);
    if (v.tag != VTIface) {
        return VUnBorrow(v);
    }

    Error err = AS(v, Error);
    if (err.tab) {
        return v;
    }

    Reader r = AS(v, Reader);
    if (unlikely(!r.tab)) {
        Panicf("NextLine: unexpected type: %t", UnpackIface(v));
    }

    return NextLineReader(zone, r);
}

Value NextLineReader(Zone *zone, Reader r) {
    Bytes out = ZBytes(zone, 128 - ValueSize);
    Error err = ReaderAppendNextLine(r, &out);
    if (err.tab) {
        free(out.a);
        return PackIface(err);
    }
    return MkStrFromBytes(out);
}

Error NextLineAppend(Zone *z, Source src, Bytes *buf) {
    Value v = ICALL(src, Next);
    Reader r = AS(v, Reader);
    if (r.tab) {
        return ReaderAppendNextLine(r, buf);
    }
    Error err = AS(v, Error);
    if (err.tab) {
        return err;
    }

    defer { VRelease(v); }
    return VStrRawWrite(v, MkIface(BytesWriter, buf));
}

Value NextLines(Zone *z, Source src) {
    Values rows = ZValues(z, 128 - 1);
    for (;;) {
        // TODO: perf: batching support
        Value row = NextLine(z, src);
        Error err = AS(row, Error);
        if (err.tab && ErrEq(err, ErrEOF)) {
            break;
        } else if (err.tab) {
            VRelease(MkListFromValues(rows));
            return PackIface(err);
        }
        APPEND(rows, row);
    }

    return MkListFromValues(rows);
}

T2(Reader, Freer) ValueToReader(CONSUME Value v, isize n, char scratch[n]) {
    assert(likely(sizeof(struct StrReader) < n));

    Reader r = AS(v, Reader);
    if (r.tab) {
        return (T2(Reader, Freer)){r};
    }

    if (v.tag == VTStr) {
        struct StrReader *sr = (void *)scratch;
        *sr = (struct StrReader){ VStrRef(&v) };

        T2(Reader, Freer) out = {
            MkIface(StrReader, sr)
        };
        if (!v.borrow) {
            out._2 = MkStoredFreer(v);
        }
        return out;
    }

    isize hdr = sizeof(struct StrReader);
    Bytes b = { scratch, hdr, -n };
    Error err = VTermWrite(v, MkIface(BytesWriter, &b));
    VRelease(v);
    if (err.tab) {
        PANICF("%w", err);
    }
    
    struct {
        struct StrReader sr;
        char buf[];
    } *p = (void *)b.a;

    p->sr = (struct StrReader){.s = (Str){ p->buf, b.len - hdr }};
    if (b.cap < 0) {
        return (T2(Reader, Freer)){ MkIface(StrReader, &p->sr) };
    }
    return (T2(Reader, Freer)){
        MkIface(StrReader, &p->sr),
        MkIface(MallocFreer, (void *)p)
    };
}

