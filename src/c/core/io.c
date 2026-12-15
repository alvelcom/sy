// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "core/buffered_io.h"
#include "core/bytes.h"
#include "core/error.h"
#include "core/fmt.h"
#include "core/io.h"
#include "core/sync.h"
#include "core/reflection.h"
#include "core/strbuf.h"
#include "core/unicode.h"

TYPE_INFO_IFACE(DirectWriter);
TYPE_INFO_IFACE(DirectReader);
TYPE_INFO_IFACE(Writer);
TYPE_INFO_IFACE(Reader);

/*
 * FD reader and writer
 */

#if !defined(__APPLE__)

    static int pollToRead(int fd, struct timespec *timeoutPtr) {
        struct pollfd spec = {
            .fd = fd,
            .events = POLLIN,
        };
        return ppoll(&spec, 1, timeoutPtr, &cancelSigSet);
    }

    static int pollToWrite(int fd, struct timespec *timeoutPtr) {
        struct pollfd spec = {
            .fd = fd,
            .events = POLLOUT,
        };
        return ppoll(&spec, 1, timeoutPtr, &cancelSigSet);
    }

#else

    static int pollToRead(int fd, struct timespec *timeoutPtr) {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(fd, &fds);
        return pselect(fd + 1, &fds, NULL, NULL, timeoutPtr, &cancelSigSet);
    }

    static int pollToWrite(int fd, struct timespec *timeoutPtr) {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(fd, &fds);
        return pselect(fd + 1, NULL, &fds, NULL, timeoutPtr, &cancelSigSet);
    }

#endif

// fdWait takes fd and waits until it becomes readable or
// when it timed out (if deadline is set to a positive number).
static always_inline Error fdWait(
    int fd, monotonic deadline,
    bool isCancelled(),
    int  poller(int fd, struct timespec *timeoutPtr)
) {
    for (;;) {
        if (unlikely(isCancelled())) {
            return ErrInterrupted;
        }
        struct timespec timeout, *timeoutPtr = NULL;
        if (deadline > 0) {
            duration left = -SINCE(deadline);
            if (left < 0) {
                return ErrDeadline;
            }
            timeout = (struct timespec){ left/Second, left%Second/Nanosecond };
            timeoutPtr = &timeout;
        }

        int nevents = poller(fd, timeoutPtr);
        if (nevents > 0) {
            return NoError;
        }
        if (nevents == 0) {
            return ErrDeadline;
        }
        if (errno == EINTR) {
            continue;
        }
        return ErrNo(errno);
    }
}

static Error fdRead(void *self, Bytes *buf, monotonic deadline) {
    int fd = (intptr_t)self;

    Bytes space = SLICE_UNUSED(*buf);
    assert(space.len > 0);

    for (;;) {
        TRY(fdWait(fd, deadline, IsThreadCanceled, pollToRead));

        isize count = read(fd, space.a, space.len);
        if (count > 0) {
            buf->len += count;
            return NoError;
        }
        if (count == 0) {
            return ErrEOF;
        }

        switch (errno) {
        default: return ErrNo(errno);
        case EINTR:
        case EAGAIN:
            continue;
        }
    }
}

static Error fdForceRead(void *self, Bytes *buf, monotonic deadline) {
    int fd = (intptr_t)self;

    Bytes space = SLICE_UNUSED(*buf);
    assert(space.len > 0);

    for (;;) {
        TRY(fdWait(fd, deadline, IsThreadForceStopped, pollToRead));

        isize count = read(fd, space.a, space.len);
        if (count > 0) {
            buf->len += count;
            return NoError;
        }
        if (count == 0) {
            return ErrEOF;
        }

        switch (errno) {
        default: return ErrNo(errno);
        case EINTR:
        case EAGAIN:
            continue;
        }
    }
}

static Error fdWrite(void *self, Bytes buf, isize *written) {
    int fd = (intptr_t)self;
    assert(buf.len >= 0);
    for (;;) {
        TRY(fdWait(fd, 0, IsThreadCanceled, pollToWrite));

        errno = 0;
        isize count = write(fd, buf.a, buf.len);
        if (count == buf.len) {
            if (written) *written += count;
            return NoError;
        }
        if (count >= 0) {
            buf = SUBSLICE(buf, count, buf.len);
            if (written) *written += count;
            continue;
        }

        switch (errno) {
        default:    return ErrNo(errno);
        case EPIPE: return ErrEnough;
        case EINTR:
        case EAGAIN:
            continue;
        }
    }
}

static Error fdForceWrite(void *self, Bytes buf, isize *written) {
    int fd = (intptr_t)self;
    assert(buf.len >= 0);
    for (;;) {
        TRY(fdWait(fd, 0, IsThreadForceStopped, pollToWrite));

        errno = 0;
        isize count = write(fd, buf.a, buf.len);
        if (count == buf.len) {
            if (written) *written += count;
            return NoError;
        }
        if (count >= 0) {
            buf = SUBSLICE(buf, count, buf.len);
            if (written) *written += count;
            continue;
        }

        switch (errno) {
        default:    return ErrNo(errno);
        case EPIPE: return ErrEnough;
        case EINTR:
        case EAGAIN:
            continue;
        }
    }
}

static void fdFree(void *self) {
    int fd = (intptr_t)self;
    close(fd);
}

Error fdFormat(void *self, struct Format fmt, Writer w) {
    return FPrintf(w, "FD(%zd)", (intptr_t)self);
}

const TypeInfo fdTI = {    
    .ifaceTI = &TITI,
    .selfTI = &fdTI,         
    .size = 0,
    .align = 0,
    .name = S("FD"),
    .Format = fdFormat,
};

IMPLEMENT_CUSTOM(DirectReader, FDDirectReader, void)
    .selfTI = &fdTI,
    .Read = fdRead
END_IMPLEMENT

IMPLEMENT_CUSTOM(DirectReader, FDDirectForceReader, void)
    .selfTI = &fdTI,
    .Read = fdForceRead
END_IMPLEMENT

IMPLEMENT_CUSTOM(DirectWriter, FDDirectWriter, void)
    .selfTI = &fdTI,
    .Write = fdWrite
END_IMPLEMENT
IMPLEMENT_CUSTOM(DirectWriter, FDDirectForceWriter, void)
    .selfTI = &fdTI,
    .Write = fdForceWrite
END_IMPLEMENT

IMPLEMENT_CUSTOM(Freer,  FDCloser, void)
    .selfTI = &fdTI,
    .Free = fdFree
END_IMPLEMENT

/*
 * Discard
 */

Writer InitDiscard(Discard *d) {
    *d = (Discard) {
        .buf = { d->space, 0, sizeof(d->space) },
    };
    return MkIface(DiscardWriter, d);
}

static Error discardWrite(void *self, Bytes buf) {
    Discard *d = self;
    d->buf = (Bytes){ d->space, 0, sizeof(d->space) };
    return NoError;
}

TYPE_INFO(Discard);
IMPLEMENT(Writer, Discard)
    .Write = discardWrite,
END_IMPLEMENT


/*
 * StrReader implements Reader for strings
 */

static Error strRead(void *self, Bytes *buf) {
    struct StrReader *r = self;

    Bytes space = SLICE_UNUSED(*buf);

    isize len = MIN(space.len, r->s.len);
    if (r->maxReadSize) {
        len = MIN(len, r->maxReadSize);
    }
    memcpy(space.a, r->s.a, len);
    r->s.a   += len;
    r->s.len -= len;
    buf->len += len;

    return len == 0 ? ErrEOF : NoError;
}

static Error strFetch(void *self) {
    return ErrEOF;
}

TYPE_INFO_FIELDS_(StrReader, struct StrReader)
    TIFIELD(struct StrReader, s,           &StrTI),
    TIFIELD(struct StrReader, maxReadSize, &isizeTI),
END_TYPE_INFO_FIELDS

IMPLEMENT_CUSTOM(Reader, StrReader, struct StrReader)
    .selfTI = &StrReaderTI,
    .Read = strRead,
    .Fetch = strFetch,
END_IMPLEMENT

Error IOCopy(Reader r, Writer w) {
    for (;;) {
        if (!r.self->len) {
            Error err = ICALL(r, Fetch);
            if (err.tab) {
                return ErrSkip(err, ErrEOF);
            }
        }

        Error err = ICALL(w, Write, *r.self);
        if (err.tab) {
            return ErrSkip(err, ErrEOF);
        }
        r.self->len = 0;
    }
}

Error ReaderMustEnd(Reader r) {
    Error err = {};
    if (r.self->len == 0) {
        err = ICALL(r, Fetch);
    }
    if (r.self->len > 0) {
        Bytes b = *r.self;
        if (b.len > 16) {
            b = SUBSLICE(b, 0, 16);
        }
        return Errorf("reader", "reader must end but got: %yq...", b);
    }
    
    return ErrSkip(err, ErrEOF);
}

/*
 * Unicode Stat Writer
 */
Writer InitUnicodeStat(UnicodeStat *stat, Writer w) {
    Bytes unused = SLICE_UNUSED(*w.self);
    *stat = (UnicodeStat){
        .buf = { unused.a, 0, unused.len },
        .writer = w,
    };
    return MkIface(UnicodeStatWriter, stat);
}

static inline void updateUnicodeStat(UnicodeStat *stat, unsigned char c) {
    stat->bytes++;
    i8 ones = __builtin_clz(~(u32)c << 24);
    switch (ones) {
    case 0:
        stat->runes++;
        stat->monoWidth++;
        if (stat->rune.c) {
            stat->badRunes++;
        }
        stat->rune.c = 0;
        stat->rune.n = 0;
        return;

    case 2:
    case 3:
    case 4:
        if (stat->rune.c) {
            stat->runes++;
            stat->badRunes++;
            stat->monoWidth++;
        }
        ones--;
        stat->rune.c = ((u32)c & 0x1F) << (6 * ones);
        stat->rune.n = ones;
        return;

    case 1:
        if (stat->rune.c == 1) {
            stat->rune.c |= c & 0x3F;
            stat->runes++;
            stat->monoWidth += RuneMonoWidth(stat->rune.c);
            stat->rune.c = 0;
            stat->rune.n = 0;
            return;
        }
        if (stat->rune.c > 1) {
            stat->rune.n--;
            stat->rune.c |= ((u32)c & 0x3F) << (6*stat->rune.n);
            return;
        } 
        /* fallthrough */

    default:
        stat->runes++;
        stat->badRunes++;
        stat->monoWidth++;
        stat->rune.c = 0;
        stat->rune.n = 0;
        return;
    }
}

static Error unicodeStatWrite(void *self, Bytes data) {
    UnicodeStat *stat = self;

    UnicodeStat local = *stat;
    for (i32 i = 0; i < stat->buf.len; i++) {
        updateUnicodeStat(&local, local.buf.a[i]);
    }
    for (i32 i = 0; i < data.len; i++) {
        updateUnicodeStat(&local, data.a[i]);
    }
    *stat = local;

    stat->writer.self->len += stat->buf.len;
    Error err = ICALL(stat->writer, Write, data);
    Bytes unused = SLICE_UNUSED(*stat->writer.self);
    stat->buf = (Bytes){ unused.a, 0, unused.len };
    return err;
}

static Error unicodeStatFlush(void *self) {
    return unicodeStatWrite(self, (Bytes){});
}

TYPE_INFO_FIELDS(UnicodeStat)
    TIFIELD(UnicodeStat, bytes,     &isizeTI),
    TIFIELD(UnicodeStat, runes,     &isizeTI),
    TIFIELD(UnicodeStat, monoWidth, &isizeTI),
END_TYPE_INFO_FIELDS
IMPLEMENT(Writer, UnicodeStat)
    .Write = unicodeStatWrite,
    .Flush = unicodeStatFlush,
END_IMPLEMENT
