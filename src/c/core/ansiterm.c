// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <stdio.h>
#include <sys/ioctl.h>
#include <termios.h>

#include "core/ansiterm.h"
#include "core/bytes.h"
#include "core/defer.h"
#include "core/error.h"
#include "core/fmt.h"
#include "core/reflection.h"

/*
 * On Locking
 *
 * Special terminal features like getting terminal size require exclusive
 * access to terminal FDs to send a query and wait for a response. This should
 * not be interrupted with other threads reading or writing to the terminal.
 *
 * Hence, ANSITermSize et al hold on to a mutex in a write/exclusive mode.
 *
 * However, simple operations (like writing to stdout) don't have to be
 * explicitly syncronized, because kernel already does it for you. You just need
 * to ensure this simple operations don't happen during a complex one.
 *
 * Hence, stdout write (atOutWrite) and other functions hold on to the mutex in
 * a read/shared mode.
 */

static Error atOutWrite(void *self, Bytes data, isize *written) {
    ANSITerm *at = self;
    NSyncMuRLock(&at->mtx);
    defer { NSyncMuRUnlock(&at->mtx); }

    return ICALL(at->out, Write, data, written);
}

static Error atErrWrite(void *self, Bytes data, isize *written) {
    ANSITerm *at = self;
    NSyncMuRLock(&at->mtx);
    defer { NSyncMuRUnlock(&at->mtx); }

    return ICALL(at->err, Write, data, written);
}

static Error atRead(void *self, Bytes *data, monotonic deadline) {
    ANSITerm *at = self;

    // fast path, don't grab exclusive lock, if it's simple read
    {
        NSyncMuRLock(&at->mtx);
        defer { NSyncMuRUnlock(&at->mtx); }

        if (likely(at->outOfOrder.len == 0)) {
            return ICALL(at->in, Read, data, deadline);
        }
    }

    // slow path, there is some outOfOrder data, do this sequentially
    NSyncMuLock(&at->mtx);
    defer { NSyncMuUnlock(&at->mtx); }

    Bytes space = SLICE_UNUSED(*data);

    isize copy = MIN(space.len, at->outOfOrder.len);
    memcpy(space.a, at->outOfOrder.a, copy);
    data->len += copy;
    at->outOfOrder.len -= copy;
    if (at->outOfOrder.len > 0) {
        memmove(at->outOfOrder.a, at->outOfOrder.a + copy, at->outOfOrder.len);
    } else {
        free(at->outOfOrder.a);
        at->outOfOrder = (Bytes){};
    }
    return NoError;
}

TYPE_INFO(ANSITerm);

IMPLEMENT(DirectReader, ANSITerm)
    .Read = atRead,
END_IMPLEMENT

IMPLEMENT_CUSTOM(DirectWriter, ANSITermOutWriter, ANSITerm)
    .selfTI = &ANSITermTI,
    .Write = atOutWrite,
END_IMPLEMENT
IMPLEMENT_CUSTOM(DirectWriter, ANSITermErrWriter, ANSITerm)
    .selfTI = &ANSITermTI,
    .Write = atErrWrite,
END_IMPLEMENT

int ANSITermInFD(ANSITerm *term) {
    DirectReader r = term->in;
    if (r.tab == &FDDirectReader) {
        return (int)(intptr_t)r.self;
    }
    return -1;
}
int ANSITermOutFD(ANSITerm *term) {
    DirectWriter w = term->out;
    if (w.tab == &FDDirectWriter || w.tab == &FDDirectForceWriter) {
        return (int)(intptr_t)w.self;
    }
    return -1;
}
int ANSITermErrFD(ANSITerm *term) {
    DirectWriter w = term->err;
    if (w.tab == &FDDirectWriter || w.tab == &FDDirectForceWriter) {
        return (int)(intptr_t)w.self;
    }
    return -1;
}

int ANSITermFD(ANSITerm *term) {
    int fd = ANSITermOutFD(term);
    if (fd >= 0) {
        return fd;
    }
    fd = ANSITermInFD(term);
    if (fd >= 0) {
        return fd;
    }
    return ANSITermErrFD(term);
}

static bool enableRawMode(int fd, struct termios *save) {
    if (tcgetattr(fd, save) == -1) {
        return false;
    }

    struct termios raw = *save;
    raw.c_iflag &= ~(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
    raw.c_lflag &= ~(ECHO | ICANON | IEXTEN | ISIG);
    raw.c_iflag |= IUTF8;
    raw.c_cflag |= CS8;
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    return tcsetattr(fd, TCSANOW, &raw) != -1;
}

static void restoreNormalMode(int fd, struct termios *save) {
    tcsetattr(fd, TCSANOW, save);
}

typedef struct {
    ANSITerm *at;
    struct termios mode;
    int fd;

    bool ok;
} Complex;

static Complex beginComplex(ANSITerm *at) {
    Complex out = {
        .at = at,
    };
    NSyncMuLock(&at->mtx);
    out.fd = ANSITermFD(at);
    out.ok = out.fd >= 0 && enableRawMode(out.fd, &out.mode);
    return out;
}

static void endComplex(Complex *c) {
    if (c->ok) {
        restoreNormalMode(c->fd, &c->mode);
    }
    NSyncMuUnlock(&c->at->mtx);
}

// waitFor reads one byte at a time while waiting for a marker. Everything
// before the marker will be appended to outOfOrder. Marker should be non empty
// and must not contain repeating bytes.
static Error waitFor(DirectReader r, Bytes marker, Bytes *outOfOrder, monotonic deadline) {
    isize got = 0;
    assert(marker.len > 0);
    for (; got < marker.len; ) {
        Bytes buf = LOCAL(Bytes, 1);
        TRY(ICALL(r, Read, &buf, deadline));
        if (buf.len != 1) {
            return Errorf("term", "expected a single byte, got none");
        }
        
        char expected = IDX(marker, got);
        if (expected == buf.a[0]) {
            got++;
        } else {
            BytesWrite(outOfOrder, SUBSLICE(marker, 0, got));
            APPEND(*outOfOrder, buf.a[0]);
            got = 0;
        }
    }
    return NoError;
}

static Error waitReply(ANSITerm *at, Bytes begin, Bytes end, Bytes *reply) {
    monotonic deadline = NOW() + Second;
    TRY(waitFor(at->in, begin, &at->outOfOrder, deadline));
    TRY(waitFor(at->in, end, reply, deadline));
    return NoError;
}

Coords ANSITermSize(ANSITerm *at) {
    struct winsize ws = {};
    int status = ioctl(ANSITermFD(at), TIOCGWINSZ, &ws);
    if (status != -1 && ws.ws_row > 0 && ws.ws_col > 0) {
        return (Coords){ ws.ws_col, ws.ws_row };
    }

    Complex c = beginComplex(at);
    defer { endComplex(&c); }
    if (!c.ok) {
        return (Coords){ -1, -1 };
    }

    monotonic start = NOW();
    Error err = ICALL(at->out, Write, B(
        "\e7"           // save cursor position
        "\e[9999;9999H" // move cursor to bottom right corner
        "\e[6n"         // report position
    ), NULL);
    if (err.tab) {
        FREE(err);
        return (Coords){ -1, -1 };
    }
    defer {
        // some terminals report position with a delay, and therefore we get a
        // restored position, not bottom right corner
        FREE(ICALL(at->out, Write, B("\e8"), NULL)); // restore position
    }

    Bytes reply = {};
    defer { free(reply.a); }
    err = waitReply(at, B("\e["), B("R"), &reply);
    if (err.tab) {
        FREE(err);
        return (Coords){ -1, -1 };
    }
    at->latency = SINCE(start);

    APPEND(reply, '\0');
    i32 width = 0, height = 0;
    if (2 != sscanf(reply.a, "%d;%d", &height, &width)) {
        return (Coords){ -1, -1 };
    }

    if (width != CLAMP((i32)width, 0, 9999) ||
        height != CLAMP((i32)height, 0, 9999)
    ) {
        return (Coords){ -1, -1 };
    }

    return (Coords){ width, height };
}

Coords ANSITermCursor(ANSITerm *at) {
    Complex c = beginComplex(at);
    defer { endComplex(&c); }
    if (!c.ok) {
        return (Coords){ -1, -1 };
    }

    monotonic start = NOW();
    Error err = ICALL(at->out, Write, B(
        "\e[6n"         // report position
    ), NULL);
    if (err.tab) {
        FREE(err);
        return (Coords){ -1, -1 };
    }

    Bytes reply = {};
    defer { free(reply.a); }
    err = waitReply(at, B("\e["), B("R"), &reply);
    if (err.tab) {
        FREE(err);
        return (Coords){ -1, -1 };
    }
    at->latency = SINCE(start);

    APPEND(reply, '\0');
    i32 x = 0, y = 0;
    if (2 != sscanf(reply.a, "%d;%d", &y, &x)) {
        return (Coords){ -1, -1 };
    }

    if (x != CLAMP((i32)x, 0, 9999) ||
        y != CLAMP((i32)y, 0, 9999)
    ) {
        return (Coords){ -1, -1 };
    }

    return (Coords){ x, y };
}

static u32 parseColor(Bytes reply) {
    assert(LAST(reply) == '\0');

    u32 r = 0, g = 0, b = 0;
    if (reply.len == 18 + 1 && 3 == sscanf(reply.a, "rgb:%04x/%04x/%04x", &r, &g, &b)) {
        return (r >> 8 << 16) | (g >> 8 << 8) | (b >> 8);
    }

    return 0;
}

u32 ANSITermFGColor(ANSITerm *at) {
    Complex c = beginComplex(at);
    defer { endComplex(&c); }
    if (!c.ok) { return 0; }

    Error err = ICALL(at->out, Write, B("\e]10;?\a"), NULL); // request background color
    if (err.tab) {
        FREE(err);
        return 0;
    }

    Bytes reply = {};
    defer { free(reply.a); }

    err = waitReply(at, B("\e]10;"), B("\a"), &reply);
    if (err.tab) {
        FREE(err);
        return 0;
    }
    APPEND(reply, '\0');

    return parseColor(reply);
}

u32 ANSITermBGColor(ANSITerm *at) {
    Complex c = beginComplex(at);
    defer { endComplex(&c); }
    if (!c.ok) { return 0; }

    Error err = ICALL(at->out, Write, B("\e]11;?\a"), NULL); // request background color
    if (err.tab) {
        FREE(err);
        return 0;
    }

    Bytes reply = {};
    defer { free(reply.a); }

    err = waitReply(at, B("\e]11;"), B("\a"), &reply);
    if (err.tab) {
        FREE(err);
        return 0;
    }
    APPEND(reply, '\0');

    return parseColor(reply);
}

u8 RGBToLuma(u32 c) {
    u32 r = c >> 16 & 0xFF;
    u32 g = c >> 8  & 0xFF;
    u32 b = c       & 0xFF;
    // derrived from BT.709 luminance:
    // Y = 0.2126R + 0.7152G + 0.0722B
    return (u8)((r*218 + g*732 + b*74) / 1024);
}

