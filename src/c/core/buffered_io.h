// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/defer.h"
#include "core/io.h"
#include "core/strbuf.h"
#include "core/sync.h"

struct BufferedReader {
    Bytes buf;
    Bytes originalBuf;
    DirectReader r;
};
extern const TypeInfo BufferedReaderTI;
IMPLEMENT_PROTO(Reader, BufferedReader, struct BufferedReader);

struct LockedLineReader {
    Bytes buf;
    bool  eof;
    DirectReader r;
    NSyncMu mutex;
};
extern const TypeInfo LockedLineReaderTI;
IMPLEMENT_PROTO(DirectReader, LockedLineReader, struct LockedLineReader);

struct BufferedWriter {
    Bytes buf;
    DirectWriter w;
};
extern const TypeInfo BufferedWriterTI;
IMPLEMENT_PROTO(Writer, BufferedWriter,     struct BufferedWriter);
IMPLEMENT_PROTO(Writer, LineBufferedWriter, struct BufferedWriter);
IMPLEMENT_PROTO(Freer, BufferedWriterFlusher, struct BufferedWriter);

#define DECL_BUF_WRITER(name, sink, size)       \
    char ALIGN16 mBufWriterSpace[size];         \
    struct BufferedWriter mBufWriter = {        \
        .buf = { mBufWriterSpace, 0, size },    \
        .w = sink                               \
    };                                          \
    defer { BufferedWriterFlusher.Free(&mBufWriter); } \
    Writer name = MkIface(BufferedWriter, &mBufWriter);

#define DECL_LINEBUF_WRITER(name, sink, size)   \
    char ALIGN16 mBufWriterSpace[size];         \
    struct BufferedWriter mBufWriter = {        \
        .buf = { mBufWriterSpace, 0, size },    \
        .w = sink                               \
    };                                          \
    defer { BufferedWriterFlusher.Free(&mBufWriter); } \
    Writer name = MkIface(LineBufferedWriter, &mBufWriter);

/*
 * Accumulator accepts writes and keeps them in a growing buffer. One can
 * redirect accumulator to another writer by calling AccumulatorRedirect and
 * it will dump all accumulated data to this writer and from now on it will
 * forward all written data there. During this time Accumulator should be the
 * only user of this writer.
 */
struct Accumulator {
    Bytes  buf;
    Writer out;
};
extern const TypeInfo AccumulatorTI;
IMPLEMENT_PROTO(Writer, AccumulatorWriter, struct Accumulator);

Error AccumulatorRedirect(struct Accumulator *self, Writer w);
void  AccumulatorClean(struct Accumulator *self);

