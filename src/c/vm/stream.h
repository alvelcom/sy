// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/freer.h"
#include "core/io.h"
#include "core/sync.h"

#include "vm/value.h"

/*
 * Source
 */
INTERFACE(SrcImp)
    /* required */
    Value (*Next)(void *self);

    /* optional */
    T2(Value, bool) (*NextBatch)(void *self); // optional
END_INTERFACE

typedef struct {
    /* public */
    Bytes  out; // part of the Reader interface
    SrcImp imp;
    ARC   *arc;

    /* private */
    Bytes buf;
    MemValue current;
    i32 batchPos, batchLen;
} Source;

TYPE_INFO_PROTO(Source);

void InitSource(Source *src);
void FinalizeSource(Source *src);
Source SourceSaveState(Source *src); // Reset source to an empty state
void SourceRestoreState(Source *src, Source *CONSUME storage);

Value SourceNext(Zone *z, Source *src);
Value SourceNextAll(Zone *z, Source *src);
T2(Value, bool) SourceNextBatch(Zone *z, Source *src);

Reader SourceAsReader(Source *src);
Reader SourceAsTextReader(Source *src);

Error NextLineAppend(Zone *z, Source *src, Bytes *buf);

/*
 * Sink
 */
INTERFACE(SinkImp)
    /* required */
    Error (*Put)(void *self, CONSUME Value v);

    /* optional */
    Error (*PutBatch )(void *self, CONSUME Value batch);
    Error (*PutReader)(void *self, DirectReader r, Freer f);
END_INTERFACE

typedef struct {
    Bytes   pending;
    bool    dirty; // set, when next put needs to add a new line
    SinkImp imp;
    ARC    *arc;
} Sink;

TYPE_INFO_PROTO(Sink);

Error SinkFlush    (Sink *sink); // flush all pending stuff (if any)
Error SinkFlushln  (Sink *sink); // same but add \n at the end if it wasn't here
void  SinkDiscard  (Sink *sink); // discard all pending stuff
Error SinkPut      (Sink *sink, CONSUME Value v);
Error SinkPutBatch (Sink *sink, CONSUME Value batch);
Error SinkPutReader(Sink *sink, CONSUME DirectReader r, Freer f);
Error SinkPutDoc   (Sink *sink, Doc doc);
bool  SinkCanPutReader(Sink *sink);
void  SinkClose    (Sink *sink);

void  SinkSaveState   (Sink *sink, Sink *ZEROED  storage); // Reset sink to an empty state
void  SinkRestoreState(Sink *sink, Sink *CONSUME storage);

IMPLEMENT_PROTO(Writer, SinkWriter, Sink);

/*
 * Byte streams
 */
IMPLEMENT_PROTO(SrcImp,  DirectReaderSrcImp,  DirectReader);
IMPLEMENT_PROTO(SinkImp, DirectWriterSinkImp, DirectWriter);

/*
 * Value Pipe
 */
typedef struct ALIGN16 {
    // private
    Value v;
    union {
        Freer freer;     // if v is a DirectReader
        struct { usize zero; bool isBatch; };
    };
} PipeItem;

// Pipe is a multiple producer—single consumer ring buffer for bytes and values
typedef struct {
    // private
    PipeItem *ring;
    u32 n;

    NSyncMu lock;
    NSyncCV canRead;
    NSyncCV canWrite;

    u32 r;
    u32 w;
    atomic bool writeClosed;
    atomic bool readClosed;

    Freer onFullClose;
} Pipe;

Pipe InitPipe(u32 size, PipeItem ring[size], Freer onFullClose);

IMPLEMENT_PROTO(SrcImp,  PipeSrcImp,      Pipe);
IMPLEMENT_PROTO(SinkImp, PipeSinkImp,     Pipe);
IMPLEMENT_PROTO(Freer,   PipeWriteCloser, Pipe);
IMPLEMENT_PROTO(Freer,   PipeReadCloser,  Pipe);

/*
 * Box
 */
typedef struct {
    NSyncMu lock;
    MemValue m;
    bool used, overflow;
} Box;
IMPLEMENT_PROTO(SinkImp, BoxSinkImp, Box);
IMPLEMENT_PROTO(Writer , BoxWriter,  Box);
Value BoxFinalize(Box *b);

/*
 * Capture
 */
typedef struct {
    NSyncMu lock;
    ExValues ex;
    bool closed;
} Capture;
IMPLEMENT_PROTO(SinkImp, CaptureSinkImp,  Capture);
IMPLEMENT_PROTO(Freer,   CaptureFreer, Capture);
ExValues CaptureClose(Capture *c);

/*
 * Empty
 */
IMPLEMENT_PROTO(SrcImp,  EmptySrcImp,  Empty);
IMPLEMENT_PROTO(SinkImp, EmptySinkImp, Empty);

