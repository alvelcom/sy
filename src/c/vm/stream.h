// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/freer.h"
#include "core/io.h"
#include "core/sync.h"

#include "vm/value.h"

INTERFACE(Source)
    Value           (*Next     )(void *self);
    T2(Value, bool) (*NextBatch)(void *self); // optional
END_INTERFACE

INTERFACE(SinkImp)
    /* required */
    Error (*Put)(void *self, CONSUME Value v);

    /* optional */
    Error (*PutBatch )(void *self, CONSUME Value batch);
    Error (*PutReader)(void *self, Reader r, Freer f);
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
Error SinkPutReader(Sink *sink, CONSUME Reader r, Freer f);
bool  SinkCanPutReader(Sink *sink);
void  SinkClose    (Sink *sink);

void  SinkSaveState   (Sink *sink, Sink *ZEROED  storage); // Reset sink to an empty state
void  SinkRestoreState(Sink *sink, Sink *CONSUME storage);

RichBlock SinkNewRichBlock(Sink *sink);
void      SinkEndRichBlock(Sink *sink, RichBlock block);

IMPLEMENT_PROTO(Writer, SinkWriter, Sink);

/*
 * Source funcs
 */
Value NextLine(Zone *zone, Source src);
Value NextLineReader(Zone *zone, Reader r);
Error NextLineAppend(Zone *z, Source src, Bytes *buf);
Value NextLines(Zone *z, Source src);
T2(Reader, Freer) ValueToReader(CONSUME Value v, isize n, char scratch[n]);

/*
 * Byte streams
 */
IMPLEMENT_PROTO(Source, ReaderSource, Reader);
IMPLEMENT_PROTO(SinkImp, DirectWriterSinkImp, DirectWriter);

/*
 * Value Pipe
 */
typedef struct ALIGN16 {
    // private
    Value v;
    union {
        Freer freer;     // if v is a Reader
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

IMPLEMENT_PROTO(Source, PipeSource, Pipe);
IMPLEMENT_PROTO(SinkImp,PipeSinkImp,   Pipe);
IMPLEMENT_PROTO(Freer,  PipeWriteCloser, Pipe);
IMPLEMENT_PROTO(Freer,  PipeReadCloser, Pipe);

/*
 * Box
 */
typedef struct {
    NSyncMu lock;
    MemValue m;
    bool used, overflow;
} Box;
IMPLEMENT_PROTO(Source,  BoxSource, Box);
IMPLEMENT_PROTO(SinkImp, BoxSinkImp,   Box);
IMPLEMENT_PROTO(Writer , BoxWriter, Box);
Value BoxFinalize(Box *b);

/*
 * Capture
 */
typedef struct {
    NSyncMu lock;
    ExValues ex;
} Capture;
IMPLEMENT_PROTO(SinkImp, CaptureSinkImp,  Capture);
IMPLEMENT_PROTO(Freer,   CaptureFreer, Capture);
ExValues CaptureFinalize(Capture *c);

/*
 * Empty
 */
IMPLEMENT_PROTO(Source,  EmptySource,  Empty);
IMPLEMENT_PROTO(SinkImp, EmptySinkImp, Empty);

