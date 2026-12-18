// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/buffered_io.h"
#include "core/bytes.h"
#include "core/reflection.h"

TYPE_INFO_FIELDS_(BufferedReader, struct BufferedReader)
    TIFIELD(struct BufferedReader, buf, &BytesTI),
    TIFIELD(struct BufferedReader, r, &DirectReaderTI),
END_TYPE_INFO_FIELDS

static Error bufFetch(void *self) {
    struct BufferedReader *br = self;
    if (br->buf.len == br->originalBuf.cap) {
        Panicf("buffer is full");
    }

    if (br->buf.a != br->originalBuf.a) {
        if (br->buf.len > 0) {
            memmove(br->originalBuf.a, br->buf.a, br->buf.len);
        }
        br->buf.a = br->originalBuf.a;
    }
    br->buf.cap = br->originalBuf.cap;
    return ICALL(br->r, Read, &br->buf, 0);
}

static Error bufRead(void *self, Bytes *out) {
    struct BufferedReader *br = self;
    Bytes unused = SLICE_UNUSED(*out);
    if (br->buf.len == 0) {
        if (unused.len > 1024) {
            return ICALL(br->r, Read, out, 0);
        }
        TRY(bufFetch(br));
    }

    isize len = MAX(unused.len, br->buf.len);
    assert(len > 0);
    memcpy(unused.a, br->buf.a, len);
    br->buf = SHIFT(br->buf, len);
    return NoError;
}

IMPLEMENT_CUSTOM(Reader, BufferedReader, struct BufferedReader)
    .selfTI = &BufferedReaderTI,
    .Fetch = bufFetch,
    .Read = bufRead,
END_IMPLEMENT

/*
 * LockedLineReader
 */

TYPE_INFO_FIELDS_(LockedLineReader, struct LockedLineReader)
    TIFIELD(struct LockedLineReader, buf, &BytesTI),
    TIFIELD(struct LockedLineReader, r, &DirectReaderTI),
END_TYPE_INFO_FIELDS

static Error lockedRead(void *self, Bytes *buf, monotonic deadline) {
    struct LockedLineReader *r = self;
    NSyncMuLock(&r->mutex);
    defer { NSyncMuUnlock(&r->mutex); }

    if (buf == NULL) {
        if (r->buf.len > 0) {
            return NoError;
        }
        Bytes single = { r->buf.a, 0, 1 };
        Error err = ICALL(r->r, Read, &single, deadline);
        r->buf.len = single.len;
        return err;
    }

    if (r->buf.len > 0) {
        isize len = MIN(buf->cap - buf->len, r->buf.len);
        FixedBytesWrite(buf, SUBSLICE(r->buf, 0, len));
        if (len < r->buf.len) {
            memmove(r->buf.a, r->buf.a + len, r->buf.len - len);
            r->buf.len -= len;
            return NoError;
        }
        r->buf.len = 0;
        if (buf->cap - buf->len == 0) {
            return NoError;
        }
    }

    isize lastLen = buf->len;
    TRY(ICALL(r->r, Read, buf, deadline));

    // copy partial line to the buffer
    isize newline = 1 + StrLastIndexByte(SHIFT(BytesToStr(*buf), lastLen), '\n');
    isize copyBack = buf->len - newline - lastLen;
    if (newline > 0 && copyBack > 0 && copyBack <= r->buf.cap) {
        memcpy(r->buf.a, buf->a + lastLen + newline, copyBack);
        r->buf.len = copyBack;
        buf->len  -= copyBack;
    }
    return NoError;
}

IMPLEMENT_CUSTOM(DirectReader, LockedLineReader, struct LockedLineReader)
    .selfTI = &LockedLineReaderTI,
    .Read = lockedRead,
END_IMPLEMENT

/*
 * BufferedWriter
 */

TYPE_INFO_FIELDS_(BufferedWriter, struct BufferedWriter)
    TIFIELD(struct BufferedWriter, buf, &BytesTI),
    TIFIELD(struct BufferedWriter, w,   &DirectWriterTI),
END_TYPE_INFO_FIELDS

static Error bufAppend(struct BufferedWriter *bw, Bytes b) {
    if (ABS(bw->buf.cap) - bw->buf.len >= b.len) {
        BytesWrite(&bw->buf, b);
        return NoError;
    }
    if (b.len >= ABS(bw->buf.cap)) {
        if (bw->buf.len) {
            Error err = ICALL(bw->w, Write, bw->buf, NULL);
            if (err.tab) {
                return err;
            }
        }
        return ICALL(bw->w, Write, b, NULL);
    }

    isize fits = ABS(bw->buf.cap) - bw->buf.len;
    isize wrote = 0; 
    BytesWrite(&bw->buf, SUBSLICE(b, 0, fits));

    Error err = ICALL(bw->w, Write, bw->buf, &wrote);
    if (err.tab) {
        return err;
    }

    bw->buf.len = 0;
    BytesWrite(&bw->buf, SUBSLICE(b, fits, b.len));
    return NoError;
}

static Error bufWriteAll(struct BufferedWriter *bw, Bytes b) {
    if (ABS(bw->buf.cap) - bw->buf.len >= b.len) {
        BytesWrite(&bw->buf, b);

        isize wrote = 0;
        Error err = ICALL(bw->w, Write, bw->buf, &wrote);
        bw->buf.len = 0;

        return err;
    }

    Error err = ICALL(bw->w, Write, bw->buf, NULL);
    bw->buf.len = 0;
    if (err.tab) {
        return err;
    }
    return ICALL(bw->w, Write, b, NULL);
}

static Error bufWrite(void *self, Bytes b) {
    struct BufferedWriter *bw = self;
    return bufAppend(bw, b);
}

static Error lineBufWrite(void *self, Bytes b) {
    struct BufferedWriter *bw = self;
    isize lastN = StrLastIndexByte((Str){ b.a, b.len }, '\n');
    if (lastN == -1) {
        return bufAppend(bw, b);
    }

    Error err = bufWriteAll(bw, SUBSLICE(b, 0, lastN + 1));
    if (err.tab) {
        return err;
    }
    return bufAppend(bw, SUBSLICE(b, lastN + 1, b.len));
}

static Error bufFlush(void *self) {
    struct BufferedWriter *bw = self;
    if (!bw->buf.len) {
        return NoError;
    }
    Error err = ICALL(bw->w, Write, bw->buf, NULL);
    bw->buf.len = 0;
    return err;
}

static void bufFlushNoError(void *self) {
    Error err = bufFlush(self);
    FREE(err);
}

IMPLEMENT_CUSTOM(Writer, BufferedWriter, struct BufferedWriter)
    .selfTI = &BufferedWriterTI,
    .Write = bufWrite,
    .Flush = bufFlush,
END_IMPLEMENT
IMPLEMENT_CUSTOM(Writer, LineBufferedWriter, struct BufferedWriter)
    .selfTI = &BufferedWriterTI,
    .Write = lineBufWrite,
    .Flush = bufFlush,
END_IMPLEMENT
IMPLEMENT_CUSTOM(Freer,  BufferedWriterFlusher, struct BufferedWriter)
    .selfTI = &BufferedWriterTI,
    .Free = bufFlushNoError,
END_IMPLEMENT

/*
 * Accumulator
 */
TYPE_INFO_FIELDS_(Accumulator, struct Accumulator)
    TIFIELD(struct Accumulator, buf, &BytesTI),
    TIFIELD(struct Accumulator, out, &WriterTI),
END_TYPE_INFO_FIELDS

static Error accWrite(void *self, Bytes b) {
    struct Accumulator *acc = self;
    if (!acc->out.tab) {
        BytesWrite(&acc->buf, b);
        return NoError;
    }

    assert(acc->buf.a == acc->out.self->a);
    assert(acc->buf.cap == acc->out.self->cap);
    acc->out.self->len = acc->buf.len;
    Error err = ICALL(acc->out, Write, b);
    acc->buf = *acc->out.self;
    return err;
}

static Error accFlush(void *self) {
    struct Accumulator *acc = self;
    if (!acc->out.tab) {
        return NoError;
    }

    assert(acc->buf.a == acc->out.self->a);
    assert(acc->buf.cap == acc->out.self->cap);
    acc->out.self->len = acc->buf.len;
    Error err = ICALL(acc->out, Flush);
    acc->buf = *acc->out.self;
    return err;
}

Error AccumulatorRedirect(struct Accumulator *acc, Writer w) {
    assert(!acc->out.tab);
    TRY(FPut(acc->buf, w));

    free(acc->buf.a);

    acc->out = w;
    acc->buf = *w.self;
    return NoError;
}

void  AccumulatorClean(struct Accumulator *acc) {
    if (!acc->out.tab) {
        free(acc->buf.a);
    }
    acc->buf = (Bytes){};
    acc->out = (Writer){};
}

IMPLEMENT_CUSTOM(Writer, AccumulatorWriter, struct Accumulator)
    .selfTI = &AccumulatorTI,
    .Write = accWrite,
    .Flush = accFlush,
END_IMPLEMENT
