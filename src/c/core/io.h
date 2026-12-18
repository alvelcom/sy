// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "error.h"

INTERFACE(DirectWriter)
    Error (*Write)(void *self, Bytes data, isize *written);
END_INTERFACE

INTERFACE(DirectReader)
    // Read reads bytes and puts them in between of buf->len and buf->cap. If
    // deadline is 0, then no timeout is set.
    Error (*Read)(void *self, Bytes *buf, monotonic deadline);
END_INTERFACE

// Reader's prototype is defined in core/error.h
INTERFACE_METHODS(Reader) // Based on Bytes *
    // Read reads bytes and appends them to *buf, i.e. it puts them to
    // buf->a[len..cap] and then increments buf->len
    Error (*Read)(void *self, Bytes *buf);

    // Fetch adds more data to the reader's buffer. The buffer should not be full.
    // Errors are forwarded without delay, hence ErrEOF means no new data can be
    // added to a buffer.
    Error (*Fetch)(void *self);
END_INTERFACE
DEFINE_TUPLE2(Reader, Freer);

// Writer's prototype is defined in core/error.h
INTERFACE_METHODS(Writer) // Based on Bytes *
    Error (*Write)(void *self, Bytes data);
    Error (*Flush)(void *self);
END_INTERFACE
 
#define FPutLit(str, w) FPut(B(str), w)
#define FPuts(str, w)   FPut(StrToBytes(str), w)

static always_inline Error FPut(Bytes data, Writer w) {
    Bytes unused = SLICE_UNUSED(*w.self);
    if (unlikely(data.len > unused.len || (data.len > 0 && LAST(data) == '\n'))) {
        return ICALL(w, Write, data);
    }

    if (data.len > 0) {
        memcpy(unused.a, data.a, (usize)data.len);
        w.self->len += data.len;
    }
    return NoError;
}

IMPLEMENT_PROTO(DirectReader, FDDirectReader, void);
IMPLEMENT_PROTO(DirectWriter, FDDirectWriter, void);
IMPLEMENT_PROTO(DirectReader, FDDirectForceReader, void); // read until ForceStop or until an EOF/other error occurs
IMPLEMENT_PROTO(DirectWriter, FDDirectForceWriter, void);
IMPLEMENT_PROTO(Freer,  FDCloser, void);

static always_inline Error WriterFlush(Writer w) {
    if (w.self->len) {
        return ICALL(w, Flush);
    }
    return NoError;
}

extern const TypeInfo fdTI;
static inline DirectReader MkFDReader(int fd)      { return MkIface(FDDirectReader, (void*)(intptr_t)fd); }
static inline DirectReader MkFDForceReader(int fd) { return MkIface(FDDirectForceReader, (void*)(intptr_t)fd); }
static inline DirectWriter MkFDWriter(int fd)      { return MkIface(FDDirectWriter, (void*)(intptr_t)fd); }
static inline DirectWriter MkFDForceWriter(int fd) { return MkIface(FDDirectForceWriter, (void*)(intptr_t)fd); }
static inline Freer  MkFDCloser(int fd)            { return MkIface(FDCloser, (void*)(intptr_t)fd); }

extern DirectReader StdIn;
extern DirectWriter StdOut;
extern DirectWriter StdErr;
extern DirectWriter StdDebug;

typedef struct {
    Bytes buf;
    char space[32 - sizeof(Bytes)];
} Discard;

Writer InitDiscard(Discard *d); 

IMPLEMENT_PROTO(Writer, DiscardWriter, Discard);

struct StrReader {
    Str   s;
    isize _; // cap
    isize maxReadSize;
};
IMPLEMENT_PROTO(Reader,    StrReader,    struct StrReader);

Error IOCopy(Reader r, Writer w);

Error ReaderMustEnd(Reader r);
Error ReaderAppendNextLine(Reader r, Bytes *buf);

typedef struct {
    Bytes buf;

    Writer writer;

    struct rune rune; // rune in progress

    isize bytes;
    isize runes;
    isize badRunes;
    isize monoWidth;
} UnicodeStat;

IMPLEMENT_PROTO(Writer, UnicodeStatWriter, UnicodeStat);
Writer InitUnicodeStat(UnicodeStat *stat, Writer w);
