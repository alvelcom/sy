// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/freer.h"
#include "core/io.h"
#include "core/sync.h"

#include "vm/value.h"

// StreamItem can be in 4 possible configurations
// - if value contains DirectReader, then *arc is valid
// - if value contains Error, then the rest should be zero
// - otherwise:
//   - if isBatch = 0, then value contains a normal value
//   - if isBatch = 1, then value contains a batch
//
// StreamItem with Error inside should only be used for function
// returns.
typedef struct {
    Value value;
    union {
        usize isBatch;
        ARC  *arc;
    };
} StreamItem;
TYPE_INFO_PROTO(StreamItem);
DEFINE_SLICE(StreamItem, StreamItems);
void FreeStreamItem(StreamItem item);

/*
 * Source
 */

INTERFACE(SrcImp)
    StreamItem (*Next)(void *self);
END_INTERFACE

typedef struct {
    Bytes  out; // part of the Reader interface
    SrcImp imp;
    ARC   *arc;

    Bytes buf;
    MemValue current;
    MemValue batch;
    i32   batchPos, batchLen;
    isize textSeen;
    ARC  *currentARC;
} Source;

TYPE_INFO_PROTO(Source);

void   InitSource        (Source *src);
void   FinalizeSource    (Source CONSUME *src);
Source SourceSaveState   (Source *src); // reset source to an empty state
void   SourceRestoreState(Source *src, Source *CONSUME storage);

Value SourceNext(Zone *z, Source *src);
Value SourceNextAll(Zone *z, Source *src);
T2(Value, bool) SourceNextBatch(Zone *z, Source *src);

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
    Error (*PutReader)(void *self, DirectReader r, ARC *f);
END_INTERFACE

typedef struct {
    Bytes   pending;
    ARC    *arc;
    SinkImp imp;
    bool    dirty; // set, when next put needs to add a new line

    bool    batchingEnabled;
    Values  batch;
    monotonic oldest; // age of an oldest item in the batch
} Sink;

TYPE_INFO_PROTO(Sink);

void InitSink        (Sink *sink);
void FinalizeSink    (Sink CONSUME *sink);
Sink SinkSaveState   (Sink *sink); // reset sink to an empty state
void SinkRestoreState(Sink *sink, Sink CONSUME *storage);

Error SinkBatching (Sink *sink, bool enable); // group individual puts together
Error SinkFlush    (Sink *sink); // flush pending stuff, but keep the incomplete line
Error SinkFlushln  (Sink *sink); // same but treat the incomplete line as a complete one
void  SinkDiscard  (Sink *sink); // discard all pending stuff
Error SinkPut      (Sink *sink, CONSUME Value v);
Error SinkPutBatch (Sink *sink, CONSUME Value batch);
Error SinkPutReader(Sink *sink, DirectReader r, ARC *arc);
Error SinkPutDoc   (Sink *sink, Doc doc);
bool  SinkCanPutReader(Sink *sink);
void  SinkClose    (Sink *sink);


IMPLEMENT_PROTO(Writer, SinkWriter, Sink);

/*
 * Byte streams
 */
IMPLEMENT_PROTO(SrcImp,  DirectReaderSrcImp,  DirectReader);
IMPLEMENT_PROTO(SinkImp, DirectWriterSinkImp, DirectWriter);

/*
 * Value Pipe
 */

// Pipe is a multiple producer—single consumer ring buffer for bytes and values
typedef struct {
    // private
    StreamItem *ring;
    u32 n;

    NSyncMu lock;
    NSyncCV canRead;
    NSyncCV canWrite;

    u32 r;
    u32 w;
    bool readFreed,  writeFreed;
    bool readClosed, writeClosed;

    Freer onFullClose; // called after both PipeWriteFreer and PipeReadFreer
} Pipe;

Pipe InitPipe(u32 size, StreamItem ring[size], Freer onFullClose);

IMPLEMENT_PROTO(SrcImp,  PipeSrcImp,      Pipe);
IMPLEMENT_PROTO(SinkImp, PipeSinkImp,     Pipe);
IMPLEMENT_PROTO(Job,     PipeWriteCloser, Pipe); // just close
IMPLEMENT_PROTO(Job,     PipeReadCloser,  Pipe); // just close
IMPLEMENT_PROTO(Freer,   PipeWriteFreer,  Pipe); // close + potentially free
IMPLEMENT_PROTO(Freer,   PipeReadFreer,   Pipe); // close + potentially free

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

Value WrapSource(Zone *z, SrcImp  imp, ARC CONSUME *arc, Job closer);
Value WrapSink  (Zone *z, SinkImp imp, ARC CONSUME *arc, Job closer);
