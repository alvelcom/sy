/*-*- mode:c;indent-tabs-mode:nil;c-basic-offset:4;tab-width:8;coding:utf-8 -*-│
│ vi: set et ft=c ts=4 sts=4 sw=4 fenc=utf-8                               :vi │
╞══════════════════════════════════════════════════════════════════════════════╡
│                                                                              │
│ Bestline ── Library for interactive pseudoteletypewriter command             │
│             sessions using ANSI Standard X3.64 control sequences             │
│                                                                              │
│ OVERVIEW                                                                     │
│                                                                              │
│   Bestline is a fork of linenoise (a popular readline alternative)           │
│   that fixes its bugs and adds the missing features while reducing           │
│   binary footprint (surprisingly) by removing bloated dependencies           │
│   which means you can finally have a permissively-licensed command           │
│   prompt w/ a 30kb footprint that's nearly as good as gnu readline           │
│                                                                              │
│ EXAMPLE                                                                      │
│                                                                              │
│   main() {                                                                   │
│       char *line;                                                            │
│       while ((line = bestlineWithHistory("IN> ", "foo"))) {                  │
│           fputs("OUT> ", stdout);                                            │
│           fputs(line, stdout);                                               │
│           fputs("\n", stdout);                                               │
│           free(line);                                                        │
│       }                                                                      │
│   }                                                                          │
│                                                                              │
│ CHANGES                                                                      │
│                                                                              │
│   - Remove bell                                                              │
│   - Add kill ring                                                            │
│   - Fix flickering                                                           │
│   - Add UTF-8 editing                                                        │
│   - Add CTRL-R search                                                        │
│   - Support unlimited lines                                                  │
│   - Add parentheses awareness                                                │
│   - React to terminal resizing                                               │
│   - Don't generate .data section                                             │
│   - Support terminal flow control                                            │
│   - Make history loading 10x faster                                          │
│   - Make multiline mode the only mode                                        │
│   - Accommodate O_NONBLOCK file descriptors                                  │
│   - Restore raw mode on process foregrounding                                │
│   - Make source code compatible with C++ compilers                           │
│   - Fix corruption issues by using generalized parsing                       │
│   - Implement nearly all GNU readline editing shortcuts                      │
│   - Remove heavyweight dependencies like printf/sprintf                      │
│   - Remove ISIG→^C→EAGAIN hack and use ephemeral handlers                    │
│   - Support running on Windows in MinTTY or CMD.EXE on Win10+                │
│   - Support diacratics, русский, Ελληνικά, 漢字, 仮名, 한글                  │
│                                                                              │
│ SHORTCUTS                                                                    │
│                                                                              │
│   CTRL-E         END                                                         │
│   CTRL-A         START                                                       │
│   CTRL-B         BACK                                                        │
│   CTRL-F         FORWARD                                                     │
│   CTRL-L         CLEAR                                                       │
│   CTRL-H         BACKSPACE                                                   │
│   CTRL-D         DELETE                                                      │
│   CTRL-Y         YANK                                                        │
│   CTRL-D         EOF (IF EMPTY)                                              │
│   CTRL-N         NEXT HISTORY                                                │
│   CTRL-P         PREVIOUS HISTORY                                            │
│   CTRL-R         SEARCH HISTORY                                              │
│   CTRL-G         CANCEL SEARCH                                               │
│   CTRL-J         INSERT NEWLINE                                              │
│   ALT-<          BEGINNING OF HISTORY                                        │
│   ALT->          END OF HISTORY                                              │
│   ALT-F          FORWARD WORD                                                │
│   ALT-B          BACKWARD WORD                                               │
│   CTRL-ALT-F     FORWARD EXPR                                                │
│   CTRL-ALT-B     BACKWARD EXPR                                               │
│   ALT-RIGHT      FORWARD EXPR                                                │
│   ALT-LEFT       BACKWARD EXPR                                               │
│   ALT-SHIFT-B    BARF EXPR                                                   │
│   ALT-SHIFT-S    SLURP EXPR                                                  │
│   ALT-SHIFT-R    RAISE EXPR                                                  │
│   CTRL-K         KILL LINE FORWARDS                                          │
│   CTRL-U         KILL LINE BACKWARDS                                         │
│   ALT-H          KILL WORD BACKWARDS                                         │
│   CTRL-W         KILL WORD BACKWARDS                                         │
│   CTRL-ALT-H     KILL WORD BACKWARDS                                         │
│   ALT-D          KILL WORD FORWARDS                                          │
│   ALT-Y          ROTATE KILL RING AND YANK AGAIN                             │
│   ALT-\          SQUEEZE ADJACENT WHITESPACE                                 │
│   CTRL-T         TRANSPOSE                                                   │
│   ALT-T          TRANSPOSE WORD                                              │
│   ALT-U          UPPERCASE WORD                                              │
│   ALT-L          LOWERCASE WORD                                              │
│   ALT-C          CAPITALIZE WORD                                             │
│   CTRL-C CTRL-C  INTERRUPT PROCESS                                           │
│   CTRL-Z         SUSPEND PROCESS                                             │
│   CTRL-\         QUIT PROCESS                                                │
│   CTRL-S         PAUSE OUTPUT                                                │
│   CTRL-Q         UNPAUSE OUTPUT (IF PAUSED)                                  │
│   CTRL-Q         ESCAPED INSERT                                              │
│   CTRL-SPACE     SET MARK                                                    │
│   CTRL-X CTRL-X  GOTO MARK                                                   │
│   PROTIP         REMAP CAPS LOCK TO CTRL                                     │
│                                                                              │
╞══════════════════════════════════════════════════════════════════════════════╡
│                                                                              │
│ Copyright 2018-2024 Justine Tunney <jtunney@gmail.com>                       │
│ Copyright 2010-2016 Salvatore Sanfilippo <antirez@gmail.com>                 │
│ Copyright 2010-2013 Pieter Noordhuis <pcnoordhuis@gmail.com>                 │
│                                                                              │
│ All rights reserved.                                                         │
│                                                                              │
│ Redistribution and use in source and binary forms, with or without           │
│ modification, are permitted provided that the following conditions are       │
│ met:                                                                         │
│                                                                              │
│  *  Redistributions of source code must retain the above copyright           │
│     notice, this list of conditions and the following disclaimer.            │
│                                                                              │
│  *  Redistributions in binary form must reproduce the above copyright        │
│     notice, this list of conditions and the following disclaimer in the      │
│     documentation and/or other materials provided with the distribution.     │
│                                                                              │
│ THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS          │
│ "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT            │
│ LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR        │
│ A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT         │
│ HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,       │
│ SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT             │
│ LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,        │
│ DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY        │
│ THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT          │
│ (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE        │
│ OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.         │
│                                                                              │
╚─────────────────────────────────────────────────────────────────────────────*/

#define _DARWIN_C_SOURCE 1 /* so SIGWINCH / IUTF8 on XNU */
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <termios.h>
#include <unistd.h>
#ifndef SIGWINCH
#define SIGWINCH 28 /* GNU/Systemd + XNU + FreeBSD + NetBSD + OpenBSD */
#endif
#ifndef IUTF8
#define IUTF8 0
#endif

#include "core/ansiterm.h"
#include "core/defer.h"
#include "core/fmt.h"
#include "core/reflection.h"
#include "core/strbuf.h"
#include "core/unicode.h"

#include "cmd/sy/bestline.h"
#include "cmd/sy/term.h"
#include "cmd/sy/text_layout.h"

TYPE_INFO_FIELDS(Completion)
    TIFIELD(Completion, text, &StrTI),
    TIFIELD(Completion, display, &StrsTI),
END_TYPE_INFO_FIELDS

TYPE_INFO_IFACE(Completer);
Completer bestlineCompleter;

#ifndef BESTLINE_MAX_RING
#define BESTLINE_MAX_RING 8
#endif

#ifndef BESTLINE_MAX_HISTORY
#define BESTLINE_MAX_HISTORY 1024
#endif

#define BESTLINE_HISTORY_PREV +1
#define BESTLINE_HISTORY_NEXT -1

#define Ctrl(C) ((C) ^ 0100)
#define Min(X, Y) ((Y) > (X) ? (X) : (Y))
#define Max(X, Y) ((Y) < (X) ? (X) : (Y))
#define Case(X, Y) \
    case X: \
        Y; \
        break
#define Read16le(X) ((255 & (X)[0]) << 000 | (255 & (X)[1]) << 010)
#define Read32le(X) \
    ((unsigned)(255 & (X)[0]) << 000 | (unsigned)(255 & (X)[1]) << 010 | \
     (unsigned)(255 & (X)[2]) << 020 | (unsigned)(255 & (X)[3]) << 030)

struct abuf {
    char *b;
    unsigned len;
    unsigned cap;
};

struct bestlineRing {
    unsigned i;
    char *p[BESTLINE_MAX_RING];
};

/* The bestlineState structure represents the state during line editing.
 * We pass this state to functions implementing specific editing
 * functionalities. */
struct bestlineState {
    int ifd; /* terminal stdin file descriptor */
    int ofd; /* terminal stdout file descriptor */

    char    *buf; /* edited line buffer */
    unsigned len; /* current edited line length */
    unsigned cap; /* edited line buffer size */
    unsigned pos; /* current buffer index */

    Coords termSize, lastTermSize; // rows and columns in terminal
    monotonic lastWrittenAt;
    duration  latency;

    // cursor keeps position offset from the top left of the prompt calculated
    // by ourselves
    Coords cursor;   
                     
    // rows is how many lines prompt and line take, completion is not included
    i32 rows;     

    i8 hasReflow; // 1 = yes, 0 = no, -1 = unknown
    i16 requestedPositions; // how many times a cursor position was requested
    Coords lastCursorPos; // cursor position as reported by terminal

    const char *prompt; /* prompt to display */
    int hindex; /* history index */
    int oldpos; /* previous refresh cursor position */
    unsigned mark; /* saved cursor position */
    unsigned yi, yj; /* boundaries of last yank */
    char seq[2][16]; /* keystroke history for yanking code */
    char final; /* set to true on last update */
    char dirty; /* if an update was squashed */
    bool pastemode; /* multiline paste */
    struct abuf full; /* used for multiline mode */

    Completions comps;
    i32 compBegin, compEnd; // range of currently shown completions
};

static const char *const kUnsupported[] = {"dumb", "cons25", "emacs"};

static int gotint;
static int gotcont;
static int gotwinch;
static signed char rawmode;
static char emacsmode;
static char llamamode;
static char balancemode;
static char ispaused;
static char iscapital;
static unsigned historylen;
static struct bestlineRing ring;
static struct sigaction orig_cont;
static struct sigaction orig_winch;
static struct termios orig_termios;
static char *history[BESTLINE_MAX_HISTORY];
static bestlineXlatCallback *xlatCallback;
static bestlineHintsCallback *hintsCallback;
static bestlineFreeHintsCallback *freeHintsCallback;

static void bestlineAtExit(void);
static void refreshLine(struct bestlineState *, bool force, bool updateCursor);
static void detectReflow(struct bestlineState *l);
static void bestlineRefreshLine(struct bestlineState *);
static Coords TermGetSize(Coords size, int ifd, int ofd);
static bool handleCursorPositionResponse(struct bestlineState *l, Str seq);

static void bestlineOnInt(int sig) {
    gotint = sig;
}

static void bestlineOnCont(int sig) {
    gotcont = sig;
}

static void bestlineOnWinch(int sig) {
    gotwinch = sig;
}

static char IsControl(unsigned c) {
    return c <= 0x1F || (0x7F <= c && c <= 0x9F);
}

static char StartsWith(const char *s, const char *prefix) {
    for (;;) {
        if (!*prefix)
            return 1;
        if (!*s)
            return 0;
        if (*s++ != *prefix++)
            return 0;
    }
}

static char EndsWith(const char *s, const char *suffix) {
    size_t n, m;
    n = strlen(s);
    m = strlen(suffix);
    if (m > n)
        return 0;
    return !memcmp(s + n - m, suffix, m);
}

bool bestlineIsXeparator(rune c) {
    return (RuneIsSeparator(c) && !RuneMirrorLeft(c) && !RuneMirrorRight(c));
}

static rune Capitalize(rune c) {
    if (!iscapital) {
        c = RuneToUpper(c);
        iscapital = 1;
    }
    return c;
}

static inline i32 Bsr(u64 x) {
    i32 b = __builtin_clzll(x);
    b ^= sizeof(x)*8 - 1;
    return b;
}

// TODO: use DecodeUTF8 from core/
struct rune DecodeUtf8(int c) {
    struct rune r;
    if (c < 252) {
        r.n = Bsr(255 & ~c);
        r.c = c & (((1 << r.n) - 1) | 3);
        r.n = 6 - r.n;
    } else {
        r.c = c & 3;
        r.n = 5;
    }
    return r;
}

static unsigned long long EncodeUtf8(unsigned c) {
    static const unsigned short kTpEnc[32 - 7] = {
        1 | 0300 << 8, 1 | 0300 << 8, 1 | 0300 << 8, 1 | 0300 << 8, 2 | 0340 << 8,
        2 | 0340 << 8, 2 | 0340 << 8, 2 | 0340 << 8, 2 | 0340 << 8, 3 | 0360 << 8,
        3 | 0360 << 8, 3 | 0360 << 8, 3 | 0360 << 8, 3 | 0360 << 8, 4 | 0370 << 8,
        4 | 0370 << 8, 4 | 0370 << 8, 4 | 0370 << 8, 4 | 0370 << 8, 5 | 0374 << 8,
        5 | 0374 << 8, 5 | 0374 << 8, 5 | 0374 << 8, 5 | 0374 << 8, 5 | 0374 << 8,
    };
    int e, n;
    unsigned long long w;
    if (c < 0200)
        return c;
    e = kTpEnc[Bsr(c) - 7];
    n = e & 0xff;
    w = 0;
    do {
        w |= 0200 | (c & 077);
        w <<= 8;
        c >>= 6;
    } while (--n);
    return c | w | e >> 8;
}

static struct rune GetUtf8(const char *p, size_t n) {
    struct rune r;
    if ((r.n = r.c = 0) < n && (r.c = p[r.n++] & 255) >= 0300) {
        r.c = DecodeUtf8(r.c).c;
        while (r.n < n && (p[r.n] & 0300) == 0200) {
            r.c = r.c << 6 | (p[r.n++] & 077);
        }
    }
    return r;
}

static char *FormatUnsigned(char *p, unsigned x) {
    char t;
    size_t i, a, b;
    i = 0;
    do {
        p[i++] = x % 10 + '0';
        x = x / 10;
    } while (x > 0);
    p[i] = '\0';
    if (i) {
        for (a = 0, b = i - 1; a < b; ++a, --b) {
            t = p[a];
            p[a] = p[b];
            p[b] = t;
        }
    }
    return p + i;
}

static void abInit(struct abuf *a) {
    a->len = 0;
    a->cap = 16;
    a->b = (char *)malloc(a->cap);
    a->b[0] = 0;
}

static char abGrow(struct abuf *a, int need) {
    int cap;
    char *b;
    cap = a->cap;
    do
        cap += cap / 2;
    while (cap < need);
    if (!(b = (char *)realloc(a->b, cap * sizeof(*a->b))))
        return 0;
    a->cap = cap;
    a->b = b;
    return 1;
}

static void abAppendw(struct abuf *a, unsigned long long w) {
    char *p;
    if (a->len + 8 > a->cap && !abGrow(a, a->len + 8))
        return;
    p = a->b + a->len;
    p[0] = (0x00000000000000FF & w) >> 000;
    p[1] = (0x000000000000FF00 & w) >> 010;
    p[2] = (0x0000000000FF0000 & w) >> 020;
    p[3] = (0x00000000FF000000 & w) >> 030;
    p[4] = (0x000000FF00000000 & w) >> 040;
    p[5] = (0x0000FF0000000000 & w) >> 050;
    p[6] = (0x00FF000000000000 & w) >> 060;
    p[7] = (0xFF00000000000000 & w) >> 070;
    a->len += w ? (Bsr(w) >> 3) + 1 : 1;
}

static void abAppend(struct abuf *a, const char *s, int len) {
    if (a->len + len + 1 > a->cap && !abGrow(a, a->len + len + 1))
        return;
    memcpy(a->b + a->len, s, len);
    a->b[a->len + len] = 0;
    a->len += len;
}

static void abAppends(struct abuf *a, const char *s) {
    abAppend(a, s, strlen(s));
}

static void abAppendu(struct abuf *a, unsigned u) {
    char b[11];
    abAppend(a, b, FormatUnsigned(b, u) - b);
}

static void abFree(struct abuf *a) {
    free(a->b);
    a->b = 0;
}

static size_t GetFdSize(int fd) {
    struct stat st;
    st.st_size = 0;
    fstat(fd, &st);
    return st.st_size;
}

static char IsCharDev(int fd) {
    struct stat st;
    st.st_mode = 0;
    fstat(fd, &st);
    return (st.st_mode & S_IFMT) == S_IFCHR;
}

static int MyPoll(int fd, int events, int timeout) {
    struct pollfd p[1];
    p[0].fd = fd;
    p[0].events = events;
    return poll(p, 1, timeout);
}

static int WaitUntilReady(int fd, int events) {
    return MyPoll(fd, events, -1);
}

static char HasPendingInput(int fd) {
    return MyPoll(fd, POLLIN, 0) == 1;
}

static char *GetLineBlock(FILE *f) {
    ssize_t rc;
    char *p = 0;
    size_t n, c = 0;
    if ((rc = getdelim(&p, &c, '\n', f)) != EOF) {
        for (n = rc; n; --n) {
            if (p[n - 1] == '\r' || p[n - 1] == '\n') {
                p[n - 1] = 0;
            } else {
                break;
            }
        }
        return p;
    } else {
        free(p);
        return 0;
    }
}

long bestlineReadCharacter(int fd, char *p, unsigned long n) {
    int e;
    size_t i;
    ssize_t rc;
    struct rune r;
    unsigned char c;
    enum { kAscii, kUtf8, kEsc, kCsi1, kCsi2, kSs, kNf, kStr, kStr2, kDone } t;
    i = 0;
    r.c = 0;
    r.n = 0;
    e = errno;
    t = kAscii;
    if (n)
        p[0] = 0;
    do {
        for (;;) {
            if (gotint) {
                errno = EINTR;
                return -1;
            }
            if (n) {
                rc = read(fd, &c, 1);
            } else {
                rc = read(fd, 0, 0);
            }
            if (rc == -1 && errno == EINTR) {
                if (!i) {
                    return -1;
                }
            } else if (rc == -1 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                if (WaitUntilReady(fd, POLLIN) == -1) {
                    if (rc == -1 && errno == EINTR) {
                        if (!i) {
                            return -1;
                        }
                    } else {
                        return -1;
                    }
                }
            } else if (rc == -1) {
                return -1;
            } else if (!rc) {
                if (!i) {
                    errno = e;
                    return 0;
                } else {
                    errno = EILSEQ;
                    return -1;
                }
            } else {
                break;
            }
        }
        if (i + 1 < n) {
            p[i] = c;
            p[i + 1] = 0;
        } else if (i < n) {
            p[i] = 0;
        }
        ++i;
        switch (t) {
        Whoopsie:
            if (n)
                p[0] = c;
            t = kAscii;
            i = 1;
            /* fallthrough */
        case kAscii:
            if (c < 0200) {
                if (c == 033) {
                    t = kEsc;
                } else {
                    t = kDone;
                }
            } else if (c >= 0300) {
                t = kUtf8;
                r = DecodeUtf8(c);
            } else {
                /* ignore overlong sequences */
            }
            break;
        case kUtf8:
            if ((c & 0300) == 0200) {
                r.c <<= 6;
                r.c |= c & 077;
                if (!--r.n) {
                    switch (r.c) {
                    case 033:
                        t = kEsc; /* parsed but not canonicalized */
                        break;
                    case 0x9b:
                        t = kCsi1; /* unusual but legal */
                        break;
                    case 0x8e: /* SS2 (Single Shift Two) */
                    case 0x8f: /* SS3 (Single Shift Three) */
                        t = kSs;
                        break;
                    case 0x90: /* DCS (Device Control String) */
                    case 0x98: /* SOS (Start of String) */
                    case 0x9d: /* OSC (Operating System Command) */
                    case 0x9e: /* PM  (Privacy Message) */
                    case 0x9f: /* APC (Application Program Command) */
                        t = kStr;
                        break;
                    default:
                        t = kDone;
                        break;
                    }
                }
            } else {
                goto Whoopsie; /* ignore underlong sequences if not eof */
            }
            break;
        case kEsc:
            if (0x20 <= c && c <= 0x2f) { /* Nf */
                /*
                 * Almost no one uses ANSI Nf sequences
                 * They overlaps with alt+graphic keystrokes
                 * We care more about being able to type alt-/
                 */
                if (c == ' ' || c == '#') {
                    t = kNf;
                } else {
                    t = kDone;
                }
            } else if (0x30 <= c && c <= 0x3f) { /* Fp */
                t = kDone;
            } else if (0x20 <= c && c <= 0x5F) { /* Fe */
                switch (c) {
                case '[':
                    t = kCsi1;
                    break;
                case 'N': /* SS2 (Single Shift Two) */
                case 'O': /* SS3 (Single Shift Three) */
                    t = kSs;
                    break;
                case 'P': /* DCS (Device Control String) */
                case 'X': /* SOS (Start of String) */
                case ']': /* OSC (Operating System Command) */
                case '^': /* PM  (Privacy Message) */
                case '_': /* APC (Application Program Command) */
                    t = kStr;
                    break;
                default:
                    t = kDone;
                    break;
                }
            } else if (0x60 <= c && c <= 0x7e) { /* Fs */
                t = kDone;
            } else if (c == 033) {
                if (i < 3) {
                    /* alt chording */
                } else {
                    t = kDone; /* esc mashing */
                    i = 1;
                }
            } else {
                t = kDone;
            }
            break;
        case kSs:
            t = kDone;
            break;
        case kNf:
            if (0x30 <= c && c <= 0x7e) {
                t = kDone;
            } else if (!(0x20 <= c && c <= 0x2f)) {
                goto Whoopsie;
            }
            break;
        case kCsi1:
            if (0x20 <= c && c <= 0x2f) {
                t = kCsi2;
            } else if (c == '[' && ((i == 3) || (i == 4 && p[1] == 033))) {
                /* linux function keys */
            } else if (0x40 <= c && c <= 0x7e) {
                t = kDone;
            } else if (!(0x30 <= c && c <= 0x3f)) {
                goto Whoopsie;
            }
            break;
        case kCsi2:
            if (0x40 <= c && c <= 0x7e) {
                t = kDone;
            } else if (!(0x20 <= c && c <= 0x2f)) {
                goto Whoopsie;
            }
            break;
        case kStr:
            switch (c) {
            case '\a':
                t = kDone;
                break;
            case 0033: /* ESC */
            case 0302: /* C1 (UTF-8) */
                t = kStr2;
                break;
            default:
                break;
            }
            break;
        case kStr2:
            switch (c) {
            case '\a':
            case '\\': /* ST (ASCII) */
            case 0234: /* ST (UTF-8) */
                t = kDone;
                break;
            default:
                t = kStr;
                break;
            }
            break;
        default:
            assert(0);
        }
    } while (t != kDone);
    errno = e;
    return i;
}

static char *GetLineChar(int fin, int fout) {
    size_t got;
    ssize_t rc;
    char seq[16];
    struct abuf a;
    struct sigaction sa[3];
    abInit(&a);
    gotint = 0;
    sigemptyset(&sa->sa_mask);
    sa->sa_flags = 0;
    sa->sa_handler = bestlineOnInt;
    sigaction(SIGINT, sa, sa + 1);
    sigaction(SIGQUIT, sa, sa + 2);
    for (;;) {
        if (gotint) {
            rc = -1;
            break;
        }
        if ((rc = bestlineReadCharacter(fin, seq, sizeof(seq))) == -1) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                if (WaitUntilReady(fin, POLLIN) > 0) {
                    continue;
                }
            }
            if (errno == EINTR) {
                continue;
            } else {
                break;
            }
        }
        if (!(got = rc)) {
            if (a.len) {
                break;
            } else {
                rc = -1;
                break;
            }
        }
        if (seq[0] == '\r') {
            if (HasPendingInput(fin)) {
                if ((rc = bestlineReadCharacter(fin, seq + 1, sizeof(seq) - 1)) > 0) {
                    if (seq[0] == '\n') {
                        break;
                    }
                } else {
                    rc = -1;
                    break;
                }
            } else {
                write(fout, "\n", 1);
                break;
            }
        } else if (seq[0] == Ctrl('D')) {
            break;
        } else if (seq[0] == '\n') {
            break;
        } else if (seq[0] == '\b') {
            while (a.len && (a.b[a.len - 1] & 0300) == 0200)
                --a.len;
            if (a.len)
                --a.len;
        }
        if (!IsControl(seq[0])) {
            abAppend(&a, seq, got);
        }
    }
    sigaction(SIGQUIT, sa + 2, 0);
    sigaction(SIGINT, sa + 1, 0);
    if (gotint) {
        abFree(&a);
        raise(gotint);
        errno = EINTR;
        rc = -1;
    }
    if (rc != -1) {
        return a.b;
    } else {
        abFree(&a);
        return 0;
    }
}

static char *GetLine(FILE *in, FILE *out) {
    if (!IsCharDev(fileno(in))) {
        return GetLineBlock(in);
    } else {
        return GetLineChar(fileno(in), fileno(out));
    }
}

static char *Copy(char *d, const char *s, size_t n) {
    memcpy(d, s, n);
    return d + n;
}

static int CompareStrings(const char *a, const char *b) {
    size_t i;
    int x, y, c;
    for (i = 0;; ++i) {
        x = RuneToLower(a[i] & 255);
        y = RuneToLower(b[i] & 255);
        if ((c = x - y) || !x) {
            return c;
        }
    }
}

static const char *FindSubstringReverse(const char *p, size_t n, const char *q, size_t m) {
    size_t i;
    if (m <= n) {
        n -= m;
        do {
            for (i = 0; i < m; ++i) {
                if (p[n + i] != q[i]) {
                    break;
                }
            }
            if (i == m) {
                return p + n;
            }
        } while (n--);
    }
    return 0;
}

static int ParseUnsigned(const char *s, void *e) {
    int c, x;
    for (x = 0; (c = *s++);) {
        if ('0' <= c && c <= '9') {
            x = Min(c - '0' + x * 10, 32767);
        } else {
            break;
        }
    }
    if (e)
        *(const char **)e = s;
    return x;
}

static int bestlineIsUnsupportedTerm(void) {
    size_t i;
    char *term;
    static char once, res;
    if (!once) {
        if ((term = getenv("TERM"))) {
            for (i = 0; i < sizeof(kUnsupported) / sizeof(*kUnsupported); i++) {
                if (!CompareStrings(term, kUnsupported[i])) {
                    res = 1;
                    break;
                }
            }
        }
        once = 1;
    }
    return res;
}

static int enableRawMode(int fd) {
    struct termios raw;
    struct sigaction sa;
    if (tcgetattr(fd, &orig_termios) != -1) {
        raw = orig_termios;
        raw.c_iflag &= ~(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
        raw.c_lflag &= ~(ECHO | ICANON | IEXTEN | ISIG);
        raw.c_iflag |= IUTF8;
        raw.c_cflag |= CS8;
        raw.c_cc[VMIN] = 1;
        raw.c_cc[VTIME] = 0;
        if (tcsetattr(fd, TCSANOW, &raw) != -1) {
            sa.sa_flags = 0;
            sa.sa_handler = bestlineOnCont;
            sigemptyset(&sa.sa_mask);
            sigaction(SIGCONT, &sa, &orig_cont);
            sa.sa_handler = bestlineOnWinch;
            sigaction(SIGWINCH, &sa, &orig_winch);
            rawmode = fd;
            gotwinch = 0;
            gotcont = 0;
            return 0;
        }
    }
    errno = ENOTTY;
    return -1;
}

static void bestlineUnpause(int fd) {
    if (ispaused) {
        tcflow(fd, TCOON);
        ispaused = 0;
    }
}

void bestlineDisableRawMode(void) {
    if (rawmode != -1) {
        bestlineUnpause(rawmode);
        sigaction(SIGCONT, &orig_cont, 0);
        sigaction(SIGWINCH, &orig_winch, 0);
        tcsetattr(rawmode, TCSANOW, &orig_termios);
        rawmode = -1;
    }
}

static int bestlineWrite(int fd, const void *p, size_t n) {
    ssize_t rc;
    size_t wrote;
    do {
        for (;;) {
            if (gotint) {
                errno = EINTR;
                return -1;
            }
            if (ispaused) {
                return 0;
            }
            rc = write(fd, p, n);
            if (rc == -1 && errno == EINTR) {
                continue;
            } else if (rc == -1 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                if (WaitUntilReady(fd, POLLOUT) == -1) {
                    if (errno == EINTR) {
                        continue;
                    } else {
                        return -1;
                    }
                }
            } else {
                break;
            }
        }
        if (rc != -1) {
            wrote = rc;
            n -= wrote;
            p = (char *)p + wrote;
        } else {
            return -1;
        }
    } while (n);
    return 0;
}

static int bestlineWriteStr(int fd, const char *p) {
    return bestlineWrite(fd, p, strlen(p));
}

static ssize_t bestlineRead(int fd, char *buf, size_t size, struct bestlineState *l) {
    size_t got;
    ssize_t rc = 0;
    do {
        if (gotint) {
            errno = EINTR;
            return -1;
        }
        if (gotcont && rawmode != -1) {
            enableRawMode(rawmode);
            if (l) {
                refreshLine(l, false, true);
            }
        } else if (gotwinch && l) {
            if (gotwinch && rawmode != -1) {
                gotwinch = 0;
                l->termSize = TermGetSize(l->termSize, l->ifd, l->ofd);
            }
            if (l->lastTermSize.x != l->termSize.x || l->lastTermSize.y != l->termSize.y) {
                detectReflow(l);
                if (l->comps.len == 0 && NanoSleep(100 * Millisecond) == -1) {
                    // to limit artifacts, redraw only when terminal size gets stable
                    continue;
                }
                refreshLine(l, false, true);
            }
        }
        rc = bestlineReadCharacter(fd, buf, size);
    } while (rc == -1 && errno == EINTR);
    if (rc != -1) {
        got = rc;
        if (got > 0 && l) {
            memcpy(l->seq[1], l->seq[0], sizeof(l->seq[0]));
            memset(l->seq[0], 0, sizeof(l->seq[0]));
            memcpy(l->seq[0], buf, Min(Min(size, got), sizeof(l->seq[0]) - 1));
        }
    }

    return rc;
}

/**
 * Returns number of rows and columns in current terminal.
 *
 * 1. Checks COLUMNS environment variable (set by Emacs)
 * 2. Tries asking termios (works for pseudoteletypewriters)
 * 3. Falls back to inband signalling (works w/ pipe or serial)
 * 4. Otherwise we conservatively assume 80 columns
 *
 * @param should be initialized by caller to zero before first call
 * @param ifd is input file descriptor
 * @param ofd is output file descriptor
 * @return window size
 */
static Coords TermGetSize(Coords size, int ifd, int ofd) {
    int x;
    ssize_t n;
    char *s, b[16];
    struct winsize ws = { .ws_row = size.y, .ws_col = size.x };
    ioctl(ofd, TIOCGWINSZ, &ws);
    if ((!ws.ws_row && (s = getenv("ROWS")) && (x = ParseUnsigned(s, 0)))) {
        ws.ws_row = x;
    }
    if ((!ws.ws_col && (s = getenv("COLUMNS")) && (x = ParseUnsigned(s, 0)))) {
        ws.ws_col = x;
    }
    if (((!ws.ws_col || !ws.ws_row)
         && bestlineRead(ifd, 0, 0, 0) != -1
         && bestlineWriteStr(
             ofd,
             "\e7"   /* save position */
             "\e[9999;9999H" /* move cursor to bottom right corner */
             "\e[6n" /* report position */
             "\e8"   /* restore position */
         ) != -1
         && (n = bestlineRead(ifd, b, sizeof(b), 0)) != -1
         && n
         && b[0]     == '\e'
         && b[1]     == '['
         && b[n - 1] == 'R'
    )) {
        char *p = b + 2;
        if ((x = ParseUnsigned(p, &p)))
           ws.ws_col = x;
        if (*p++ == ';' && (x = ParseUnsigned(p, 0)))
           ws.ws_row = x;
    }
    if (!ws.ws_col)
       ws.ws_col = 80;
    if (!ws.ws_row)
       ws.ws_row = 24;

    return (Coords){ ws.ws_col, ws.ws_row };
}

/* Clear the screen. Used to handle ctrl+l */
void bestlineClearScreen(int fd) {
    bestlineWriteStr(fd, "\033[H" /* move cursor to top left corner */
                         "\033[2J"); /* erase display */
}

static char bestlineGrow(struct bestlineState *ls, size_t n) {
    char *p;
    size_t m;
    m = ls->cap;
    if (m >= n)
        return 1;
    do
        m += m >> 1;
    while (m < n);
    if (!(p = (char *)realloc(ls->buf, m * sizeof(*ls->buf))))
        return 0;
    ls->buf = p;
    ls->cap = m;
    return 1;
}

i32 renderCompletions(struct bestlineState *ls, struct abuf *ab, i32 rows) {
    if (ls->comps.len == 0) {
        return 0;
    }
    i32 height = MIN(20, ls->termSize.y - rows);
    if (height <= 0) {
        return 0;
    }

    Arena tmp = {};
    defer { FreeArena(&tmp); }

    Bytes sb = {};
    defer { free(sb.a); }
    Writer wsb = MkIface(BytesWriter, &sb);

    FPutLit("\r\n", wsb);

    Strs lines = ARENA_MAKE_SLICE(&tmp, Strs, height, height);
    i32  pos = ls->compBegin;
    for (i32 column = 0; pos < ls->comps.len; column++) {
        i32 longestLine = 0;
        for (i32 i = 0; i < lines.len; i++) {
            longestLine = MAX(longestLine, (i32)TermWidth(lines.a[i], NULL, NULL));
        }
        i32 width = ls->termSize.x - longestLine - (column ? 2 : 0);
        if (column > 0 && 3*width < 2*longestLine/column) {
            break;
        }
        i32 columns = MAX(1, width / 60);
        i32 columnWidth = width / columns - 2*(columns - 1);

        Str2s table = {};
        for (isize i = 0; i + pos < ls->comps.len && i < height; i++) {
            APPEND_ARENA(&tmp, table, (Str2){
                ls->comps.a[pos + i].display,
                ls->comps.a[pos + i].description,
            });
        }
        T2(Strs, i32) rendered = RenderValueAndDescription(
            &tmp, table, columnWidth, height
        );

        pos += rendered._2;
        for (i32 i = 0; i < lines.len; i++) {
            i32 cur = TermWidth(lines.a[i], NULL, NULL);
            lines.a[i] = APrintf(
                &tmp, "%s%s%s",
                lines.a[i], 
                SUBSLICE(spaces, 0, longestLine - cur + (column > 0 ? 2 : 0)),
                i < rendered._1.len ? rendered._1.a[i] : S("")
            );
        }
    }
    ls->compEnd = pos;

    FJoin(wsb, lines, S("\e[0K\n\r")); // erase line forwards, add new line
    abAppend(ab, sb.a, sb.len);

    return lines.len;
}

/* This is an helper function for bestlineEdit() and is called when the
 * user types the <tab> key in order to complete the string currently in the
 * input.
 *
 * The state of the editing is encapsulated into the pointed bestlineState
 * structure as described in the structure definition. */
static isize bestlineCompleteLine(struct bestlineState *ls, char *seq, int size) {
    Completer comp = bestlineCompleter;
    if (!comp.tab) {
        return 0;
    }

    CompleteResult result = ICALL(comp, Complete, InplaceStr(ls->buf), ls->pos);
    defer { FREE(result.freer); }

    bool needRefresh = false;
    if (result.text.len > ls->len) {
        if (!bestlineGrow(ls, result.text.len + 1)) {
            return 0;
        }
        memcpy(ls->buf, result.text.a, result.text.len);
        ls->buf[result.text.len] = 0;

        ls->pos += result.text.len - ls->len;
        ls->len  = result.text.len;
        needRefresh = true;
    }

    Completions lc = result.completions;
    if (lc.len <= 1) {
        if (needRefresh) {
            bestlineRefreshLine(ls);
        }
        return 0;
    }

    ls->comps = lc;
    ls->compBegin = 0;
    ls->compEnd = -1;
    bestlineRefreshLine(ls);

    defer {
        ls->comps = (Completions){};
        ls->compBegin = -1;
        ls->compEnd = -1;
        bestlineRefreshLine(ls);
    }

    for (;;) {
        bestlineRefreshLine(ls);

compRead:
        isize nread = bestlineRead(ls->ifd, seq, size, ls);

        if (nread < 1) {
            return -1;
        }
        if (handleCursorPositionResponse(ls, (Str){ seq, nread })) {
            goto compRead;
        } else if (seq[0] == '\t') {
            if (ls->compEnd >= 0) {
                if (ls->compEnd < ls->comps.len) {
                    ls->compBegin = ls->compEnd;
                } else {
                    ls->compBegin = 0;
                }
                ls->compEnd = -1;
            }
        } else {
            return nread;
        }
    }
}

static void bestlineEditHistoryGoto(struct bestlineState *l, unsigned i) {
    size_t n;
    if (historylen <= 1)
        return;
    if (i > historylen - 1)
        return;
    i = CLAMP(i, (unsigned)0, (unsigned)historylen - 1);
    free(history[historylen - 1 - l->hindex]);
    history[historylen - 1 - l->hindex] = strdup(l->buf);
    l->hindex = i;
    n = strlen(history[historylen - 1 - l->hindex]);
    bestlineGrow(l, n + 1);
    n = Min(n, l->cap - 1);
    memcpy(l->buf, history[historylen - 1 - l->hindex], n);
    l->buf[n] = 0;
    l->len = l->pos = n;
    bestlineRefreshLine(l);
}

static void bestlineEditHistoryMove(struct bestlineState *l, int dx) {
    bestlineEditHistoryGoto(l, l->hindex + dx);
}

static char *bestlineMakeSearchPrompt(struct abuf *ab, int fail, const char *s, int n) {
    ab->len = 0;
    abAppendw(ab, '(');
    if (fail)
        abAppends(ab, "failed ");
    abAppends(ab, "reverse-i-search `\033[4m");
    abAppend(ab, s, n);
    abAppends(ab, "\033[24m");
    abAppends(ab, s + n);
    abAppendw(ab, Read32le("') "));
    return ab->b;
}

static int bestlineSearch(struct bestlineState *l, char *seq, int size) {
    char *p;
    char isstale;
    struct abuf ab;
    struct abuf prompt;
    unsigned i, j, k, matlen;
    const char *oldprompt, *q;
    int rc, fail, added, oldpos, oldindex;
    if (historylen <= 1)
        return 0;
    abInit(&ab);
    abInit(&prompt);
    oldpos = l->pos;
    oldprompt = l->prompt;
    oldindex = l->hindex;
    for (fail = matlen = 0;;) {
        l->prompt = bestlineMakeSearchPrompt(&prompt, fail, ab.b, matlen);
        refreshLine(l, false, false);
        fail = 1;
        added = 0;
        j = l->pos;
        i = l->hindex;

reread:
        rc = bestlineRead(l->ifd, seq, size, l);
        if (rc <= 0) {
            break;
        }

        if (handleCursorPositionResponse(l, (Str){ seq, rc })) {
            goto reread;
        }
        if (seq[0] == Ctrl('?') || seq[0] == Ctrl('H')) {
            if (ab.len) {
                --ab.len;
                matlen = Min(matlen, ab.len);
            }
        } else if (seq[0] == Ctrl('R')) {
            if (j) {
                --j;
            } else if (i + 1 < historylen) {
                ++i;
                j = strlen(history[historylen - 1 - i]);
            }
        } else if (seq[0] == Ctrl('G')) {
            bestlineEditHistoryGoto(l, oldindex);
            l->pos = oldpos;
            rc = 0;
            break;
        } else if (IsControl(seq[0])) { /* only sees canonical c0 */
            break;
        } else {
            abAppend(&ab, seq, rc);
            added = rc;
        }

        isstale = 0;
        while (i < historylen) {
            p = history[historylen - 1 - i];
            k = strlen(p);
            if (!isstale) {
                j = Min(k, j + ab.len);
            } else {
                isstale = 0;
                j = k;
            }
            if ((q = FindSubstringReverse(p, j, ab.b, ab.len))) {
                bestlineEditHistoryGoto(l, i);
                l->pos = q - p;
                fail = 0;
                if (added) {
                    matlen += added;
                    added = 0;
                }
                break;
            } else {
                isstale = 1;
                ++i;
            }
        }
    }
    l->prompt = oldprompt;
    bestlineRefreshLine(l);
    abFree(&prompt);
    abFree(&ab);
    bestlineRefreshLine(l);
    return rc;
}

static void bestlineRingFree(void) {
    size_t i;
    for (i = 0; i < BESTLINE_MAX_RING; ++i) {
        if (ring.p[i]) {
            free(ring.p[i]);
            ring.p[i] = 0;
        }
    }
}

static void bestlineRingPush(const char *p, size_t n) {
    char *q;
    if (!n)
        return;
    if (!(q = (char *)malloc(n + 1)))
        return;
    ring.i = (ring.i + 1) % BESTLINE_MAX_RING;
    free(ring.p[ring.i]);
    ring.p[ring.i] = (char *)memcpy(q, p, n);
    ring.p[ring.i][n] = 0;
}

static void bestlineRingRotate() {
    size_t i;
    for (i = 0; i < BESTLINE_MAX_RING; ++i) {
        ring.i = (ring.i - 1) % BESTLINE_MAX_RING;
        if (ring.p[ring.i])
            break;
    }
}

static char *bestlineRefreshHints(struct bestlineState *l) {
    char *hint;
    struct abuf ab;
    const char *ansi1 = "\033[90m", *ansi2 = "\033[39m";
    if (!hintsCallback)
        return 0;
    if (!(hint = hintsCallback(l->buf, &ansi1, &ansi2)))
        return 0;
    abInit(&ab);
    if (ansi1)
        abAppends(&ab, ansi1);
    abAppends(&ab, hint);
    if (ansi2)
        abAppends(&ab, ansi2);
    if (freeHintsCallback)
        freeHintsCallback(hint);
    return ab.b;
}

static size_t Backward(struct bestlineState *l, size_t pos) {
    if (pos) {
        do
            --pos;
        while (pos && (l->buf[pos] & 0300) == 0200);
    }
    return pos;
}

static int bestlineEditMirrorLeft(struct bestlineState *l, int res[2]) {
    unsigned c, pos, left, right, depth, index;
    if ((pos = Backward(l, l->pos))) {
        right = GetUtf8(l->buf + pos, l->len - pos).c;
        if ((left = RuneMirrorLeft(right))) {
            depth = 0;
            index = pos;
            do {
                pos = Backward(l, pos);
                c = GetUtf8(l->buf + pos, l->len - pos).c;
                if (c == right) {
                    ++depth;
                } else if (c == left) {
                    if (depth) {
                        --depth;
                    } else {
                        res[0] = pos;
                        res[1] = index;
                        return 0;
                    }
                }
            } while (pos);
        }
    }
    return -1;
}

static int bestlineEditMirrorRight(struct bestlineState *l, int res[2]) {
    struct rune rune;
    unsigned pos, left, right, depth, index;
    pos = l->pos;
    rune = GetUtf8(l->buf + pos, l->len - pos);
    left = rune.c;
    if ((right = RuneMirrorRight(left))) {
        depth = 0;
        index = pos;
        do {
            pos += rune.n;
            rune = GetUtf8(l->buf + pos, l->len - pos);
            if (rune.c == left) {
                ++depth;
            } else if (rune.c == right) {
                if (depth) {
                    --depth;
                } else {
                    res[0] = index;
                    res[1] = pos;
                    return 0;
                }
            }
        } while (pos + rune.n < l->len);
    }
    return -1;
}

static int bestlineEditMirror(struct bestlineState *l, int res[2]) {
    int rc;
    rc = bestlineEditMirrorLeft(l, res);
    if (rc == -1)
        rc = bestlineEditMirrorRight(l, res);
    return rc;
}

static Coords readCursorPosition(int fd) {
    char buf[64];
    isize n = bestlineRead(fd, buf, sizeof(buf), 0);
    if (n <= 5 || buf[0] != '\e' || buf[1] != '[' || buf[n - 1] != 'R') {
        return (Coords){ -1, -1 };
    }

    char *p = buf + 2;
    i32 y = ParseUnsigned(p, &p);
    if (*p == ';') {
        p++;
    }
    i32 x = ParseUnsigned(p, 0);
    if (x == 0 || y == 0) {
        return (Coords){ -1, -1 };
    }
    return (Coords){ x-1, y-1 };
}

static void detectReflow(struct bestlineState *l) {
    if (l->hasReflow != -1) {
        return;
    }
    if (l->lastCursorPos.x <= 0 || HasPendingInput(l->ifd)) {
        return;
    }
    if (bestlineWriteStr(
            l->ofd,
            "\e[6n"  // report position
             "\e7"   // save position
             "\e[9999;9999H" // move cursor to bottom right corner
             "\e[6n" // report position
             "\e8"   // restore position
        ) < 0
    ) {
        return;
    }

    Coords cursor = readCursorPosition(l->ifd);
    if (cursor.x < 0 || cursor.y < 0) {
        return;
    }
    Coords term = readCursorPosition(l->ifd);
    if (term.x < 0 || term.y < 0) {
        return;
    }
    term.x++;
    term.y++;

    bool notFirst = l->cursor.y > 0;

    if (term.x < l->lastTermSize.x) {
        // terminal is shrinking
        if (cursor.x > l->lastCursorPos.x) {
            l->hasReflow = 1;
            return;
        }
        if (cursor.y > l->lastCursorPos.y) {
            l->hasReflow = 1;
            return;
        }

        if (   cursor.y == l->lastCursorPos.y
            && cursor.x <  l->lastCursorPos.x
            && term.x-1 <  l->lastCursorPos.x
        ) {
            l->hasReflow = 0;
            return;
        } 
        if (notFirst
            && cursor.x == l->lastCursorPos.x
            && cursor.y == l->lastCursorPos.y
        ) {
            l->hasReflow = 0;
            return;
        }
    } else if (term.x > l->lastTermSize.x) {
        // terminal is expanding
        if (!notFirst) {
            return;
        }
        if (cursor.x < l->lastCursorPos.x) {
            l->hasReflow = 1;
            return;
        }
        if (cursor.y < l->lastCursorPos.y) {
            l->hasReflow = 1;
            return;
        }
        if (cursor.x == l->lastCursorPos.x && cursor.y == l->lastCursorPos.y) {
            l->hasReflow = 0;
            return;
        }
    }
}

static void refreshLine(struct bestlineState *l, bool force, bool updateCursor) {
    int plen, rows;
    unsigned x, xn, yn, width, pwidth;

    /*
     * synchonize the i/o state
     */
    if (ispaused) {
        if (force) {
            bestlineUnpause(l->ofd);
        } else {
            return;
        }
    }
    if (!force && HasPendingInput(l->ifd)) {
        l->dirty = 1;
        return;
    }

    i32 flip[2];
    bool hasflip = !l->final && !bestlineEditMirror(l, flip);

    const char *buf = l->buf;
    i32 pos = l->pos;
    i32 len = l->len;
    xn = l->termSize.x;
    yn = l->termSize.y;
    plen = strlen(l->prompt);
    pwidth = TermWidth((Str){ l->prompt, plen }, NULL, NULL);

    bool haswides;
    width = TermWidth((Str){ buf, len }, &haswides, NULL);

    /*
     * handle the case where the line is larger than the whole display
     * gnu readline actually isn't able to deal with this situation!!!
     * we kludge xn to address the edge case of wide chars on the edge
     */
    for (i32 tn = xn - (char)haswides * 2;;) {
        struct rune rune;
        if (pwidth + width + 1 < tn * yn)
            break; /* we're fine */
        if (!len || width < 2)
            break; /* we can't do anything */
        if (pwidth + 2 > tn * yn)
            break; /* we can't do anything */
        if (pos > len / 2) {
            /* hide content on the left if we're editing on the right */
            rune = GetUtf8(buf, len);
            buf += rune.n;
            len -= rune.n;
            pos -= rune.n;
        } else {
            /* hide content on the right if we're editing on left */
            i32 t = len;
            while (len && (buf[len - 1] & 0300) == 0200)
                --len;
            if (len)
                --len;
            rune = GetUtf8(buf + len, t - len);
        }
        width -= RuneMonoWidth(rune.c);
    }
    pos = CLAMP(pos, 0, len);

    /*
     * now generate the terminal codes to update the line
     *
     * since we support unlimited lines it's important that we don't
     * clear the screen before we draw the screen. doing that causes
     * flickering. the key with terminals is to overwrite cells, and
     * then use \e[K and \e[J to clear everything else.
     *
     * we make the assumption that prompts and hints may contain ansi
     * sequences, but the buffer does not.
     *
     * we need to handle the edge case where a wide character like 度
     * might be at the edge of the window, when there's one cell left.
     * so we can't use division based on string width to compute the
     * coordinates and have to track it as we go.
     */
    i32 cy = -1;
    i32 cx = -1;
    rows = 1;

    struct abuf ab;
    abInit(&ab);
    defer { abFree(&ab); }

    // the cursor might be located in the second or later line of the editing,
    // move it to the first line
    i32 moveUp = l->cursor.y;
    if (l->termSize.x != l->lastTermSize.x) {
        if (l->hasReflow != 0) {
            moveUp = TermUpdateCursor(
                (Coords){ pwidth, 0 },
                l->termSize.x,
                (Str){ buf, len }
            ).y;
        }
    }
    if (moveUp) {
        abAppends(&ab, "\e[");
        abAppendu(&ab, moveUp);
        abAppendw(&ab, 'A'); /* cursor up clamped */
    }

    if (l->hasReflow == 0) {
        abAppendw(&ab, '\r');
    } else {
        // make sure the line before the prompt was terminated with \n,
        // otherwise both line before and prompt will be considered as
        // a single line and reflow will result in a mess
        abAppends(
            &ab,
            "\e[1A"     // move 1 up
            "\r\n"      // start a new line
        );
    }

    //abAppends(&ab, "\e]133;A\a");
    abAppends(&ab, l->prompt);
    //abAppends(&ab, "\e]133;B\a");

    Coords cursor = { -1, -1 };

    x = pwidth;
    for (isize i = 0; i < len; ) {
        if (i == pos) {
            cy = 0;
            cx = x;
            cursor = (Coords){ x, rows - 1 };
            if (updateCursor) {
                abAppends(&ab, "\e[6n"); // report cursor position
            }
        }

        isize oldI = i;
        rune r = StrNextRune((Str){ buf, len }, &i);
        i32  w = RuneMonoWidth(r);
        if (x + w > xn) {
            if (cy >= 0)
                ++cy;
            if (x < xn) {
                abAppends(&ab, "\033[K"); /* clear line forward */
            }
            ++rows;
            x = 0;
        }
        x += w;

        bool flipit = hasflip && (oldI == flip[0] || oldI == flip[1]);
        if (flipit) {
            abAppends(&ab, "\033[1m");  // bold
        }
        abAppendw(&ab, EncodeUtf8(r));
        if (flipit) {
            abAppends(&ab, "\033[22m"); // reset bold
        }
    }
    /*
     * if we are at the very end of the screen with our prompt, we need
     * to emit a newline and move the prompt to the first column.
     */
    if (pos && pos == len && x >= xn) {
        /* abAppends(&ab, "\n\r"); */
        abAppends(&ab, " \e[1D");
    }
    if (x >= xn) {
        x = 0;
        rows++;
    }
    if (len == pos) {
        cy = 0;
        cx = x;
        cursor = (Coords){ x, rows - 1};
        if (updateCursor) {
            abAppends(&ab, "\e[6n"); // report cursor position
        }
    }

    assert(cursor.x >= 0);
    if (cx < 0) {
        cx = x;
    }

    char *hint;
    if (!l->final && (hint = bestlineRefreshHints(l))) {
        if (TermWidth(InplaceStr(hint), NULL, NULL) < xn - x) {
            abAppends(&ab, hint);
        }
        free(hint);
    }

    if (cy == -1) {
        cy = 0;
    }

    abAppends(&ab, "\e[0K"); // erase line forwards
    cy += renderCompletions(l, &ab, rows);
    abAppends(&ab, "\e[J");  // erase display forwards

    /*
     * move cursor to right position
     */
    if (cy > 0) {
        abAppends(&ab, "\e[");
        abAppendu(&ab, cy);
        abAppendw(&ab, 'A'); /* cursor up */
    }
    if (cx > 0) {
        abAppendw(&ab, Read32le("\r\e["));
        abAppendu(&ab, cx);
        abAppendw(&ab, 'C'); /* cursor right */
    } else if (cx == 0) {
        abAppendw(&ab, '\r'); /* start */
    }

    /*
     * send codes to terminal
     */
    l->lastWrittenAt = NOW();
    bestlineWrite(l->ofd, ab.b, ab.len);

    l->cursor = cursor;
    l->rows = rows;
    l->lastTermSize = l->termSize;
    l->dirty = 0;
    l->oldpos = Max(0, cy);
    l->requestedPositions += updateCursor ? 1 : 0;
    l->lastCursorPos = (Coords){ -1, -1 };
}

static void bestlineRefreshLine(struct bestlineState *l) {
    refreshLine(l, false, true);
}

static void bestlineRefreshLineForce(struct bestlineState *l) {
    refreshLine(l, true, true);
}

static void bestlineEditInsert(struct bestlineState *l, const char *p, size_t n) {
    if (!bestlineGrow(l, l->len + n + 1))
        return;
    memmove(l->buf + l->pos + n, l->buf + l->pos, l->len - l->pos);
    memcpy(l->buf + l->pos, p, n);
    l->pos += n;
    l->len += n;
    l->buf[l->len] = 0;
    refreshLine(l, false, true);
}

static void bestlineEditHome(struct bestlineState *l) {
    l->pos = 0;
    bestlineRefreshLine(l);
}

static void bestlineEditEnd(struct bestlineState *l) {
    l->pos = l->len;
    bestlineRefreshLine(l);
}

static void bestlineEditUp(struct bestlineState *l) {
    bestlineEditHistoryMove(l, BESTLINE_HISTORY_PREV);
}

static void bestlineEditDown(struct bestlineState *l) {
    bestlineEditHistoryMove(l, BESTLINE_HISTORY_NEXT);
}

static void bestlineEditBof(struct bestlineState *l) {
    bestlineEditHistoryGoto(l, historylen - 1);
}

static void bestlineEditEof(struct bestlineState *l) {
    bestlineEditHistoryGoto(l, 0);
}

static void bestlineEditRefresh(struct bestlineState *l) {
    bestlineClearScreen(l->ofd);
    bestlineRefreshLine(l);
}

static size_t Forward(struct bestlineState *l, size_t pos) {
    return pos + GetUtf8(l->buf + pos, l->len - pos).n;
}

static size_t Backwards(struct bestlineState *l, size_t pos, bool pred(rune)) {
    size_t i;
    struct rune r;
    while (pos) {
        i = Backward(l, pos);
        r = GetUtf8(l->buf + i, l->len - i);
        if (pred(r.c)) {
            pos = i;
        } else {
            break;
        }
    }
    return pos;
}

static size_t Forwards(struct bestlineState *l, size_t pos, bool pred(rune)) {
    struct rune r;
    while (pos < l->len) {
        r = GetUtf8(l->buf + pos, l->len - pos);
        if (pred(r.c)) {
            pos += r.n;
        } else {
            break;
        }
    }
    return pos;
}

static size_t ForwardWord(struct bestlineState *l, size_t pos) {
    pos = Forwards(l, pos, RuneIsSeparator);
    pos = Forwards(l, pos, RuneNotSeparator);
    return pos;
}

static size_t BackwardWord(struct bestlineState *l, size_t pos) {
    pos = Backwards(l, pos, RuneIsSeparator);
    pos = Backwards(l, pos, RuneNotSeparator);
    return pos;
}

static size_t EscapeWord(struct bestlineState *l, size_t i) {
    size_t j;
    struct rune r;
    for (; i && i < l->len; i += r.n) {
        if (i < l->len) {
            r = GetUtf8(l->buf + i, l->len - i);
            if (RuneIsSeparator(r.c))
                break;
        }
        if ((j = i)) {
            do
                --j;
            while (j && (l->buf[j] & 0300) == 0200);
            r = GetUtf8(l->buf + j, l->len - j);
            if (RuneIsSeparator(r.c))
                break;
        }
    }
    return i;
}

static void bestlineEditLeft(struct bestlineState *l) {
    l->pos = Backward(l, l->pos);
    bestlineRefreshLine(l);
}

static void bestlineEditRight(struct bestlineState *l) {
    if (l->pos == l->len)
        return;
    do
        l->pos++;
    while (l->pos < l->len && (l->buf[l->pos] & 0300) == 0200);
    bestlineRefreshLine(l);
}

static void bestlineEditLeftWord(struct bestlineState *l) {
    l->pos = BackwardWord(l, l->pos);
    bestlineRefreshLine(l);
}

static void bestlineEditRightWord(struct bestlineState *l) {
    l->pos = ForwardWord(l, l->pos);
    bestlineRefreshLine(l);
}

static void bestlineEditLeftExpr(struct bestlineState *l) {
    int mark[2];
    l->pos = Backwards(l, l->pos, bestlineIsXeparator);
    if (!bestlineEditMirrorLeft(l, mark)) {
        l->pos = mark[0];
    } else {
        l->pos = Backwards(l, l->pos, RuneNotSeparator);
    }
    bestlineRefreshLine(l);
}

static void bestlineEditRightExpr(struct bestlineState *l) {
    int mark[2];
    l->pos = Forwards(l, l->pos, bestlineIsXeparator);
    if (!bestlineEditMirrorRight(l, mark)) {
        l->pos = Forward(l, mark[1]);
    } else {
        l->pos = Forwards(l, l->pos, RuneNotSeparator);
    }
    bestlineRefreshLine(l);
}

static void bestlineEditDelete(struct bestlineState *l) {
    size_t i;
    if (l->pos == l->len)
        return;
    i = Forward(l, l->pos);
    memmove(l->buf + l->pos, l->buf + i, l->len - i + 1);
    l->len -= i - l->pos;
    bestlineRefreshLine(l);
}

static void bestlineEditRubout(struct bestlineState *l) {
    size_t i;
    if (!l->pos)
        return;
    i = Backward(l, l->pos);
    memmove(l->buf + i, l->buf + l->pos, l->len - l->pos + 1);
    l->len -= l->pos - i;
    l->pos = i;
    bestlineRefreshLine(l);
}

static void bestlineEditDeleteWord(struct bestlineState *l) {
    size_t i;
    if (l->pos == l->len)
        return;
    i = ForwardWord(l, l->pos);
    bestlineRingPush(l->buf + l->pos, i - l->pos);
    memmove(l->buf + l->pos, l->buf + i, l->len - i + 1);
    l->len -= i - l->pos;
    bestlineRefreshLine(l);
}

static void bestlineEditRuboutWord(struct bestlineState *l) {
    size_t i;
    if (!l->pos)
        return;
    i = BackwardWord(l, l->pos);
    bestlineRingPush(l->buf + i, l->pos - i);
    memmove(l->buf + i, l->buf + l->pos, l->len - l->pos + 1);
    l->len -= l->pos - i;
    l->pos = i;
    bestlineRefreshLine(l);
}

static void bestlineEditXlatWord(struct bestlineState *l, rune xlat(rune)) {
    unsigned c;
    size_t i, j;
    struct rune r;
    struct abuf ab;
    abInit(&ab);
    i = Forwards(l, l->pos, RuneIsSeparator);
    for (j = i; j < l->len; j += r.n) {
        r = GetUtf8(l->buf + j, l->len - j);
        if (RuneIsSeparator(r.c))
            break;
        if ((c = xlat(r.c)) != r.c) {
            abAppendw(&ab, EncodeUtf8(c));
        } else { /* avoid canonicalization */
            abAppend(&ab, l->buf + j, r.n);
        }
    }
    if (ab.len && bestlineGrow(l, i + ab.len + l->len - j + 1)) {
        l->pos = i + ab.len;
        abAppend(&ab, l->buf + j, l->len - j);
        l->len = i + ab.len;
        memcpy(l->buf + i, ab.b, ab.len + 1);
        bestlineRefreshLine(l);
    }
    abFree(&ab);
}

static void bestlineEditLowercaseWord(struct bestlineState *l) {
    bestlineEditXlatWord(l, RuneToLower);
}

static void bestlineEditUppercaseWord(struct bestlineState *l) {
    bestlineEditXlatWord(l, RuneToUpper);
}

static void bestlineEditCapitalizeWord(struct bestlineState *l) {
    iscapital = 0;
    bestlineEditXlatWord(l, Capitalize);
}

static void bestlineEditKillLeft(struct bestlineState *l) {
    size_t diff, old_pos;
    bestlineRingPush(l->buf, l->pos);
    old_pos = l->pos;
    l->pos = 0;
    diff = old_pos - l->pos;
    memmove(l->buf + l->pos, l->buf + old_pos, l->len - old_pos + 1);
    l->len -= diff;
    bestlineRefreshLine(l);
}

static void bestlineEditKillRight(struct bestlineState *l) {
    bestlineRingPush(l->buf + l->pos, l->len - l->pos);
    l->buf[l->pos] = '\0';
    l->len = l->pos;
    bestlineRefreshLine(l);
}

static void bestlineEditYank(struct bestlineState *l) {
    char *p;
    size_t n;
    if (!ring.p[ring.i])
        return;
    n = strlen(ring.p[ring.i]);
    if (!bestlineGrow(l, l->len + n + 1))
        return;
    if (!(p = (char *)malloc(l->len - l->pos + 1)))
        return;
    memcpy(p, l->buf + l->pos, l->len - l->pos + 1);
    memcpy(l->buf + l->pos, ring.p[ring.i], n);
    memcpy(l->buf + l->pos + n, p, l->len - l->pos + 1);
    free(p);
    l->yi = l->pos;
    l->yj = l->pos + n;
    l->pos += n;
    l->len += n;
    bestlineRefreshLine(l);
}

static void bestlineEditRotate(struct bestlineState *l) {
    if ((l->seq[1][0] == Ctrl('Y') || (l->seq[1][0] == 033 && l->seq[1][1] == 'y'))) {
        if (l->yi < l->len && l->yj <= l->len) {
            memmove(l->buf + l->yi, l->buf + l->yj, l->len - l->yj + 1);
            l->len -= l->yj - l->yi;
            l->pos -= l->yj - l->yi;
        }
        bestlineRingRotate();
        bestlineEditYank(l);
    }
}

static void bestlineEditTranspose(struct bestlineState *l) {
    char *q, *p;
    size_t a, b, c;
    b = l->pos;
    if (b == l->len)
        --b;
    a = Backward(l, b);
    c = Forward(l, b);
    if (!(a < b && b < c))
        return;
    p = q = (char *)malloc(c - a);
    p = Copy(p, l->buf + b, c - b);
    p = Copy(p, l->buf + a, b - a);
    assert((size_t)(p - q) == c - a);
    memcpy(l->buf + a, q, p - q);
    l->pos = c;
    free(q);
    bestlineRefreshLine(l);
}

static void bestlineEditTransposeWords(struct bestlineState *l) {
    char *q, *p;
    size_t i, pi, xi, xj, yi, yj;
    i = l->pos;
    if (i == l->len) {
        i = Backwards(l, i, RuneIsSeparator);
        i = Backwards(l, i, RuneNotSeparator);
    }
    pi = EscapeWord(l, i);
    xj = Backwards(l, pi, RuneIsSeparator);
    xi = Backwards(l, xj, RuneNotSeparator);
    yi = Forwards(l, pi, RuneIsSeparator);
    yj = Forwards(l, yi, RuneNotSeparator);
    if (!(xi < xj && xj < yi && yi < yj))
        return;
    p = q = (char *)malloc(yj - xi);
    p = Copy(p, l->buf + yi, yj - yi);
    p = Copy(p, l->buf + xj, yi - xj);
    p = Copy(p, l->buf + xi, xj - xi);
    assert((size_t)(p - q) == yj - xi);
    memcpy(l->buf + xi, q, p - q);
    l->pos = yj;
    free(q);
    bestlineRefreshLine(l);
}

static void bestlineEditSqueeze(struct bestlineState *l) {
    size_t i, j;
    i = Backwards(l, l->pos, RuneIsSeparator);
    j = Forwards(l, l->pos, RuneIsSeparator);
    if (!(i < j))
        return;
    memmove(l->buf + i, l->buf + j, l->len - j + 1);
    l->len -= j - i;
    l->pos = i;
    bestlineRefreshLine(l);
}

static void bestlineEditMark(struct bestlineState *l) {
    l->mark = l->pos;
}

static void bestlineEditGoto(struct bestlineState *l) {
    if (l->mark > l->len)
        return;
    l->pos = Min(l->mark, l->len);
    bestlineRefreshLine(l);
}

static size_t bestlineEscape(char *d, const char *s, size_t n) {
    char *p;
    size_t i;
    unsigned c, w, l;
    for (p = d, l = i = 0; i < n; ++i) {
        switch ((c = s[i] & 255)) {
            Case('\a', w = Read16le("\\a"));
            Case('\b', w = Read16le("\\b"));
            Case('\t', w = Read16le("\\t"));
            Case('\n', w = Read16le("\\n"));
            Case('\v', w = Read16le("\\v"));
            Case('\f', w = Read16le("\\f"));
            Case('\r', w = Read16le("\\r"));
            Case('"', w = Read16le("\\\""));
            Case('\'', w = Read16le("\\\'"));
            Case('\\', w = Read16le("\\\\"));
        default:
            if (c <= 0x1F || c == 0x7F || (c == '?' && l == '?')) {
                w = Read16le("\\x");
                w |= "0123456789abcdef"[(c & 0xF0) >> 4] << 020;
                w |= "0123456789abcdef"[(c & 0x0F) >> 0] << 030;
            } else {
                w = c;
            }
            break;
        }
        p[0] = (w & 0x000000ff) >> 000;
        p[1] = (w & 0x0000ff00) >> 010;
        p[2] = (w & 0x00ff0000) >> 020;
        p[3] = (w & 0xff000000) >> 030;
        p += (Bsr(w) >> 3) + 1;
        l = w;
    }
    return p - d;
}

static void bestlineEditInsertEscape(struct bestlineState *l) {
    size_t m;
    ssize_t n;
    char seq[16];
    char esc[sizeof(seq) * 4];
    if ((n = bestlineRead(l->ifd, seq, sizeof(seq), l)) > 0) {
        m = bestlineEscape(esc, seq, n);
        bestlineEditInsert(l, esc, m);
    }
}

static void bestlineEditInterrupt(void) {
    gotint = SIGINT;
}

static void bestlineEditQuit(void) {
    gotint = SIGQUIT;
}

static void bestlineEditSuspend(void) {
    raise(SIGSTOP);
}

static void bestlineEditPause(struct bestlineState *l) {
    tcflow(l->ofd, TCOOFF);
    ispaused = 1;
}

static void bestlineEditCtrlq(struct bestlineState *l) {
    if (ispaused) {
        bestlineUnpause(l->ofd);
        bestlineRefreshLineForce(l);
    } else {
        bestlineEditInsertEscape(l);
    }
}

/**
 * Moves last item inside current s-expression to outside, e.g.
 *
 *     (a| b c)
 *     (a| b) c
 *
 * The cursor position changes only if a paren is moved before it:
 *
 *     (a b    c   |)
 *     (a b)    c   |
 *
 * To accommodate non-LISP languages we connect unspaced outer symbols:
 *
 *     f(a,| b, g())
 *     f(a,| b), g()
 *
 * Our standard keybinding is ALT-SHIFT-B.
 */
static void bestlineEditBarf(struct bestlineState *l) {
    struct rune r;
    unsigned long w;
    size_t i, pos, depth = 0;
    unsigned lhs, rhs, end, *stack = 0;
    /* go as far right within current s-expr as possible */
    for (pos = l->pos;; pos += r.n) {
        if (pos == l->len)
            goto Finish;
        r = GetUtf8(l->buf + pos, l->len - pos);
        if (depth) {
            if (r.c == stack[depth - 1]) {
                --depth;
            }
        } else {
            if ((rhs = RuneMirrorRight(r.c))) {
                stack = (unsigned *)realloc(stack, ++depth * sizeof(*stack));
                stack[depth - 1] = rhs;
            } else if (RuneMirrorLeft(r.c)) {
                end = pos;
                break;
            }
        }
    }
    /* go back one item */
    pos = Backwards(l, pos, bestlineIsXeparator);
    for (;; pos = i) {
        if (!pos)
            goto Finish;
        i = Backward(l, pos);
        r = GetUtf8(l->buf + i, l->len - i);
        if (depth) {
            if (r.c == stack[depth - 1]) {
                --depth;
            }
        } else {
            if ((lhs = RuneMirrorLeft(r.c))) {
                stack = (unsigned *)realloc(stack, ++depth * sizeof(*stack));
                stack[depth - 1] = lhs;
            } else if (RuneIsSeparator(r.c)) {
                break;
            }
        }
    }
    pos = Backwards(l, pos, bestlineIsXeparator);
    /* now move the text */
    r = GetUtf8(l->buf + end, l->len - end);
    memmove(l->buf + pos + r.n, l->buf + pos, end - pos);
    w = EncodeUtf8(r.c);
    for (i = 0; i < r.n; ++i) {
        l->buf[pos + i] = w;
        w >>= 8;
    }
    if (l->pos > pos) {
        l->pos += r.n;
    }
    bestlineRefreshLine(l);
Finish:
    free(stack);
}

/**
 * Moves first item outside current s-expression to inside, e.g.
 *
 *     (a| b) c d
 *     (a| b c) d
 *
 * To accommodate non-LISP languages we connect unspaced outer symbols:
 *
 *     f(a,| b), g()
 *     f(a,| b, g())
 *
 * Our standard keybinding is ALT-SHIFT-S.
 */
static void bestlineEditSlurp(struct bestlineState *l) {
    char rp[6];
    struct rune r;
    size_t pos, depth = 0;
    unsigned rhs, point = 0, start = 0, *stack = 0;
    /* go to outside edge of current s-expr */
    for (pos = l->pos; pos < l->len; pos += r.n) {
        r = GetUtf8(l->buf + pos, l->len - pos);
        if (depth) {
            if (r.c == stack[depth - 1]) {
                --depth;
            }
        } else {
            if ((rhs = RuneMirrorRight(r.c))) {
                stack = (unsigned *)realloc(stack, ++depth * sizeof(*stack));
                stack[depth - 1] = rhs;
            } else if (RuneMirrorLeft(r.c)) {
                point = pos;
                pos += r.n;
                start = pos;
                break;
            }
        }
    }
    /* go forward one item */
    pos = Forwards(l, pos, bestlineIsXeparator);
    for (; pos < l->len; pos += r.n) {
        r = GetUtf8(l->buf + pos, l->len - pos);
        if (depth) {
            if (r.c == stack[depth - 1]) {
                --depth;
            }
        } else {
            if ((rhs = RuneMirrorRight(r.c))) {
                stack = (unsigned *)realloc(stack, ++depth * sizeof(*stack));
                stack[depth - 1] = rhs;
            } else if (RuneIsSeparator(r.c)) {
                break;
            }
        }
    }
    /* now move the text */
    memcpy(rp, l->buf + point, start - point);
    memmove(l->buf + point, l->buf + start, pos - start);
    memcpy(l->buf + pos - (start - point), rp, start - point);
    bestlineRefreshLine(l);
    free(stack);
}

static void bestlineEditRaise(struct bestlineState *l) {
    (void)l;
}

static char IsBalanced(struct abuf *buf) {
    unsigned i, d;
    for (d = i = 0; i < buf->len; ++i) {
        if (buf->b[i] == '(')
            ++d;
        else if (d > 0 && buf->b[i] == ')')
            --d;
    }
    return d == 0;
}

static void bestlineEditAddLine(struct bestlineState *l) {
    l->final = 1;
    bestlineEditEnd(l);
    bestlineRefreshLineForce(l);
    l->final = 0;
    abAppend(&l->full, l->buf, l->len);
    l->prompt = "   ";
    abAppends(&l->full, "\n");
    l->len = 0;
    l->pos = 0;
    bestlineWriteStr(l->ofd, "\r\n");
    bestlineRefreshLineForce(l);
}

static bool handleCursorPositionResponse(struct bestlineState *l, Str seq) {
    if (l->requestedPositions == 0 || seq.len < 5) {
        return false;
    }
    if (seq.len < 5 || seq.a[0] != '\e' || seq.a[1] != '[' || LAST(seq) != 'R') {
        return false;
    }

    l->requestedPositions--;

    const char *p = seq.a + 2;
    Coords pos;
    pos.y = ParseUnsigned(p, &p);
    if (*p == ';') {
        p++;
    }
    pos.x = ParseUnsigned(p, 0);

    if (pos.x != 0 && pos.y != 0) {
        l->lastCursorPos = (Coords){ pos.x-1, pos.y-1 };
    } else {
        l->lastCursorPos = (Coords){ -1, -1 };
    }

    if (l->requestedPositions == 0) {
        l->latency = SINCE(l->lastWrittenAt);
    }
    return true;
}

/**
 * Runs bestline engine.
 *
 * This function is the core of the line editing capability of bestline.
 * It expects 'fd' to be already in "raw mode" so that every key pressed
 * will be returned ASAP to read().
 *
 * The resulting string is put into 'buf' when the user type enter, or
 * when ctrl+d is typed.
 *
 * Returns chomped character count in buf >=0 or -1 on eof / error
 */
static ssize_t bestlineEdit(
    int stdin_fd, int stdout_fd, const char *prompt, const char *init, char **obuf
) {
    const char *promptnotnull = prompt ? prompt : "";
    const char *promptlastnl = strrchr(promptnotnull, '\n');

    struct bestlineState l = {
        .ifd = stdin_fd,
        .ofd = stdout_fd,
        .hasReflow = -1,
        .cap = 32,
        .buf = malloc(32),
        .prompt = promptlastnl ? promptlastnl + 1 : promptnotnull,
        .termSize = TermGetSize((Coords){}, l.ifd, l.ofd),
    };
    l.buf[0] = 0;

    abInit(&l.full);
    bestlineHistoryAdd("");
    bestlineWriteStr(l.ofd, promptnotnull);
    init = init ? init : "";
    bestlineEditInsert(&l, init, strlen(init));

    char seq[128];
    while (1) {
        if (l.dirty)
            bestlineRefreshLineForce(&l);

        isize rc = bestlineRead(l.ifd, seq, sizeof(seq), &l);

        if (rc > 0) {
            if (seq[0] == Ctrl('R')) {
                rc = bestlineSearch(&l, seq, sizeof(seq));
                if (!rc) {
                    continue;
                }
            } else if (seq[0] == '\t') {
                rc = bestlineCompleteLine(&l, seq, sizeof(seq));
                if (!rc) {
                    continue;
                }
            }
        }

        usize nread;
        if (rc > 0) {
            nread = rc;
        } else if (!rc && l.len) {
            nread = 1;
            seq[0] = '\r';
            seq[1] = 0;
        } else {
            if (historylen) {
                free(history[--historylen]);
                history[historylen] = 0;
            }
            free(l.buf);
            abFree(&l.full);
            return -1;
        }

        switch (seq[0]) {
            Case(Ctrl('P'), bestlineEditUp(&l));
            Case(Ctrl('E'), bestlineEditEnd(&l));
            Case(Ctrl('N'), bestlineEditDown(&l));
            Case(Ctrl('A'), bestlineEditHome(&l));
            Case(Ctrl('B'), bestlineEditLeft(&l));
            Case(Ctrl('@'), bestlineEditMark(&l));
            Case(Ctrl('Y'), bestlineEditYank(&l));
            Case(Ctrl('Q'), bestlineEditCtrlq(&l));
            Case(Ctrl('F'), bestlineEditRight(&l));
            Case(Ctrl('\\'), bestlineEditQuit());
            Case(Ctrl('S'), bestlineEditPause(&l));
            Case(Ctrl('?'), bestlineEditRubout(&l));
            Case(Ctrl('H'), bestlineEditRubout(&l));
            Case(Ctrl('L'), bestlineEditRefresh(&l));
            Case(Ctrl('Z'), bestlineEditSuspend());
            Case(Ctrl('U'), bestlineEditKillLeft(&l));
            Case(Ctrl('T'), bestlineEditTranspose(&l));
            Case(Ctrl('K'), bestlineEditKillRight(&l));
            Case(Ctrl('W'), bestlineEditRuboutWord(&l));
        case Ctrl('C'):
            if (emacsmode) {
                if (bestlineRead(l.ifd, seq, sizeof(seq), &l) != 1)
                    break;
                switch (seq[0]) {
                    Case(Ctrl('C'), bestlineEditInterrupt());
                    Case(Ctrl('B'), bestlineEditBarf(&l));
                    Case(Ctrl('S'), bestlineEditSlurp(&l));
                    Case(Ctrl('R'), bestlineEditRaise(&l));
                default:
                    break;
                }
            } else {
                bestlineEditInterrupt();
            }
            break;
        case Ctrl('X'):
            if (l.seq[1][0] == Ctrl('X')) {
                bestlineEditGoto(&l);
            }
            break;
        case Ctrl('D'):
            if (l.len) {
                bestlineEditDelete(&l);
            } else {
                if (historylen) {
                    free(history[--historylen]);
                    history[historylen] = 0;
                }
                free(l.buf);
                abFree(&l.full);
                return -1;
            }
            break;
        case '\n':
            bestlineEditAddLine(&l);
            break;
        case '\r': {
            char is_finished = 1;
            char needs_strip = 0;
            if (historylen) {
                free(history[--historylen]);
                history[historylen] = 0;
            }
            l.final = 1;
            l.pos = l.len;
            refreshLine(&l, true, false);
            l.final = 0;
            abAppend(&l.full, l.buf, l.len);
            if (l.pastemode)
                is_finished = 0;
            if (balancemode)
                if (!IsBalanced(&l.full))
                    is_finished = 0;
            if (llamamode)
                if (StartsWith(l.full.b, "\"\"\""))
                    needs_strip = is_finished = l.full.len > 6 && EndsWith(l.full.b, "\"\"\"");
            if (is_finished) {
                if (needs_strip) {
                    int len = l.full.len - 6;
                    *obuf = strndup(l.full.b + 3, len);
                    abFree(&l.full);
                    free(l.buf);
                    return len;
                } else {
                    *obuf = l.full.b;
                    free(l.buf);
                    return l.full.len;
                }
            } else {
                l.prompt = "   ";
                abAppends(&l.full, "\n");
                l.len = 0;
                l.pos = 0;
                bestlineWriteStr(stdout_fd, "\r\n");
                bestlineRefreshLineForce(&l);
            }
            break;
        }
        case 033:
            if (nread < 2)
                break;
            switch (seq[1]) {
                Case('<', bestlineEditBof(&l));
                Case('>', bestlineEditEof(&l));
                Case('B', bestlineEditBarf(&l));
                Case('S', bestlineEditSlurp(&l));
                Case('R', bestlineEditRaise(&l));
                Case('y', bestlineEditRotate(&l));
                Case('\\', bestlineEditSqueeze(&l));
                Case('b', bestlineEditLeftWord(&l));
                Case('f', bestlineEditRightWord(&l));
                Case('h', bestlineEditRuboutWord(&l));
                Case('d', bestlineEditDeleteWord(&l));
                Case('l', bestlineEditLowercaseWord(&l));
                Case('u', bestlineEditUppercaseWord(&l));
                Case('c', bestlineEditCapitalizeWord(&l));
                Case('t', bestlineEditTransposeWords(&l));
                Case(Ctrl('B'), bestlineEditLeftExpr(&l));
                Case(Ctrl('F'), bestlineEditRightExpr(&l));
                Case(Ctrl('H'), bestlineEditRuboutWord(&l));
            case '[':
                if (nread == 6 && !memcmp(seq, "\033[200~", 6)) {
                    l.pastemode = 1;
                    break;
                }
                if (nread == 6 && !memcmp(seq, "\033[201~", 6)) {
                    l.pastemode = 0;
                    break;
                }
                if (nread < 3)
                    break;
                if (handleCursorPositionResponse(&l, (Str){ seq, nread })) {
                    break;
                }

                if (seq[2] >= '0' && seq[2] <= '9') {
                    if (nread < 4)
                        break;
                    if (seq[3] == '~') {
                        switch (seq[2]) {
                            Case('1', bestlineEditHome(&l)); /* \e[1~ */
                            Case('3', bestlineEditDelete(&l)); /* \e[3~ */
                            Case('4', bestlineEditEnd(&l)); /* \e[4~ */
                        default:
                            break;
                        }
                    } else if (nread == 10 && !memcmp(seq, "\033[27;2;13~", 10)) {
                        bestlineEditAddLine(&l);
                    }
                } else {
                    switch (seq[2]) {
                        Case('A', bestlineEditUp(&l));
                        Case('B', bestlineEditDown(&l));
                        Case('C', bestlineEditRight(&l));
                        Case('D', bestlineEditLeft(&l));
                        Case('H', bestlineEditHome(&l));
                        Case('F', bestlineEditEnd(&l));
                    default:
                        break;
                    }
                }
                break;
            case 'O':
                if (nread < 3)
                    break;
                switch (seq[2]) {
                    Case('A', bestlineEditUp(&l));
                    Case('B', bestlineEditDown(&l));
                    Case('C', bestlineEditRight(&l));
                    Case('D', bestlineEditLeft(&l));
                    Case('H', bestlineEditHome(&l));
                    Case('F', bestlineEditEnd(&l));
                    Case('M', bestlineEditAddLine(&l));
                default:
                    break;
                }
                break;
            case 033:
                if (nread < 3)
                    break;
                switch (seq[2]) {
                case '[':
                    if (nread < 4)
                        break;
                    switch (seq[3]) {
                        Case('C', bestlineEditRightExpr(&l)); /* \e\e[C alt-right */
                        Case('D', bestlineEditLeftExpr(&l)); /* \e\e[D alt-left */
                    default:
                        break;
                    }
                    break;
                case 'O':
                    if (nread < 4)
                        break;
                    switch (seq[3]) {
                        Case('C', bestlineEditRightExpr(&l)); /* \e\eOC alt-right */
                        Case('D', bestlineEditLeftExpr(&l)); /* \e\eOD alt-left */
                    default:
                        break;
                    }
                    break;
                default:
                    break;
                }
                break;
            default:
                break;
            }
            break;
        default:
            if (!IsControl(seq[0])) { /* only sees canonical c0 */
                if (xlatCallback) {
                    rune r = GetUtf8(seq, nread).c;
                    u64 w = EncodeUtf8(xlatCallback(r));
                    nread = 0;
                    do {
                        seq[nread++] = w;
                    } while ((w >>= 8));
                }
                bestlineEditInsert(&l, seq, nread);
            }
            break;
        }
    }
}

void bestlineFree(void *ptr) {
    free(ptr);
}

void bestlineHistoryFree(void) {
    size_t i;
    for (i = 0; i < BESTLINE_MAX_HISTORY; i++) {
        if (history[i]) {
            free(history[i]);
            history[i] = 0;
        }
    }
    historylen = 0;
}

static void bestlineAtExit(void) {
    bestlineDisableRawMode();
    bestlineHistoryFree();
    bestlineRingFree();
}

int bestlineHistoryAdd(const char *line) {
    char *linecopy;
    if (!BESTLINE_MAX_HISTORY)
        return 0;
    if (historylen && !strcmp(history[historylen - 1], line))
        return 0;
    if (!(linecopy = strdup(line)))
        return 0;
    if (historylen == BESTLINE_MAX_HISTORY) {
        free(history[0]);
        memmove(history, history + 1, sizeof(char *) * (BESTLINE_MAX_HISTORY - 1));
        historylen--;
    }
    history[historylen++] = linecopy;
    return 1;
}

/**
 * Saves line editing history to file.
 *
 * @return 0 on success, or -1 w/ errno
 */
int bestlineHistorySave(const char *filename) {
    FILE *fp;
    unsigned j;
    mode_t old_umask;
    old_umask = umask(S_IXUSR | S_IRWXG | S_IRWXO);
    fp = fopen(filename, "w");
    umask(old_umask);
    if (!fp)
        return -1;
    chmod(filename, S_IRUSR | S_IWUSR);
    for (j = 0; j < historylen; j++) {
        fputs(history[j], fp);
        fputc('\n', fp);
    }
    fclose(fp);
    return 0;
}

/**
 * Loads history from the specified file.
 *
 * If the file doesn't exist, zero is returned and this will do nothing.
 * If the file does exists and the operation succeeded zero is returned
 * otherwise on error -1 is returned.
 *
 * @return 0 on success, or -1 w/ errno
 */
int bestlineHistoryLoad(const char *filename) {
    char **h;
    int rc, fd, err;
    size_t i, j, k, n, t;
    char *m, *e, *p, *q, *f, *s;
    err = errno, rc = 0;
    if (!BESTLINE_MAX_HISTORY)
        return 0;
    if (!(h = (char **)calloc(2 * BESTLINE_MAX_HISTORY, sizeof(char *))))
        return -1;
    if ((fd = open(filename, O_RDONLY | O_CLOEXEC)) != -1) {
        if ((n = GetFdSize(fd))) {
            if ((m = (char *)mmap(0, n, PROT_READ, MAP_SHARED, fd, 0)) != MAP_FAILED) {
                for (i = 0, e = (p = m) + n; p < e; p = f + 1) {
                    if (!(q = (char *)memchr(p, '\n', e - p)))
                        q = e;
                    for (f = q; q > p; --q) {
                        if (q[-1] != '\n' && q[-1] != '\r')
                            break;
                    }
                    if (q > p) {
                        h[i * 2 + 0] = p;
                        h[i * 2 + 1] = q;
                        i = (i + 1) % BESTLINE_MAX_HISTORY;
                    }
                }
                bestlineHistoryFree();
                for (j = 0; j < BESTLINE_MAX_HISTORY; ++j) {
                    if (h[(k = (i + j) % BESTLINE_MAX_HISTORY) * 2]) {
                        if ((s = (char *)malloc((t = h[k * 2 + 1] - h[k * 2]) + 1))) {
                            memcpy(s, h[k * 2], t), s[t] = 0;
                            history[historylen++] = s;
                        }
                    }
                }
                munmap(m, n);
            } else {
                rc = -1;
            }
        }
        close(fd);
    } else if (errno == ENOENT) {
        errno = err;
    } else {
        rc = -1;
    }
    free(h);
    return rc;
}

/**
 * Like bestlineRaw, but with the additional parameter init used as the buffer
 * initial value.
 */
char *bestlineRawInit(const char *prompt, const char *init, int infd, int outfd) {
    char *buf;
    ssize_t rc;
    static char once;
    struct sigaction sa[3];
    if (!once)
        atexit(bestlineAtExit), once = 1;
    if (enableRawMode(infd) == -1)
        return 0;
    buf = 0;
    gotint = 0;
    sigemptyset(&sa->sa_mask);
    sa->sa_flags = 0;
    sa->sa_handler = bestlineOnInt;
    sigaction(SIGINT, sa, sa + 1);
    sigaction(SIGQUIT, sa, sa + 2);
    // bestlineWriteStr(outfd, "\e]133;D\a");
    bestlineWriteStr(outfd, "\033[?2004h"); // enable bracketed paste mode
    rc = bestlineEdit(infd, outfd, prompt, init, &buf);
    bestlineWriteStr(outfd, "\033[?2004l"); // disable bracketed paste mode
    // bestlineWriteStr(outfd, "\e]133;C\a");
    bestlineDisableRawMode();
    sigaction(SIGQUIT, sa + 2, 0);
    sigaction(SIGINT, sa + 1, 0);
    if (gotint) {
        free(buf);
        buf = 0;
        raise(gotint);
        errno = EINTR;
        rc = -1;
    }
    bestlineWriteStr(outfd, "\r\n");
    if (rc != -1) {
        return buf;
    } else {
        free(buf);
        return 0;
    }
}

/**
 * Reads line interactively.
 *
 * This function can be used instead of bestline() in cases where we
 * know for certain we're dealing with a terminal, which means we can
 * avoid linking any stdio code.
 *
 * @return chomped allocated string of read line or null on eof/error
 */
char *bestlineRaw(const char *prompt, int infd, int outfd) {
    return bestlineRawInit(prompt, "", infd, outfd);
}

/**
 * Like bestline, but with the additional parameter init used as the buffer
 * initial value. The init parameter is only used if the terminal has basic
 * capabilites.
 */
char *bestlineInit(const char *prompt, const char *init) {
    if (prompt && *prompt && (strchr(prompt, '\t') || strchr(prompt + 1, '\r'))) {
        errno = EINVAL;
        return 0;
    }
    if ((!isatty(fileno(stdin)) || !isatty(fileno(stdout)))) {
        if (prompt && *prompt && (IsCharDev(fileno(stdin)) && IsCharDev(fileno(stdout)))) {
            fputs(prompt, stdout);
            fflush(stdout);
        }
        return GetLine(stdin, stdout);
    } else if (bestlineIsUnsupportedTerm()) {
        if (prompt && *prompt) {
            fputs(prompt, stdout);
            fflush(stdout);
        }
        return GetLine(stdin, stdout);
    } else {
        fflush(stdout);
        return bestlineRawInit(prompt, init, fileno(stdin), fileno(stdout));
    }
}

/**
 * Reads line intelligently.
 *
 * The high level function that is the main API of the bestline library.
 * This function checks if the terminal has basic capabilities, just checking
 * for a blacklist of inarticulate terminals, and later either calls the line
 * editing function or uses dummy fgets() so that you will be able to type
 * something even in the most desperate of the conditions.
 *
 * @param prompt is printed before asking for input if we have a term
 *     and this may be set to empty or null to disable and prompt may
 *     contain ansi escape sequences, color, utf8, etc.
 * @return chomped allocated string of read line or null on eof/error
 */
char *bestline(const char *prompt) {
    return bestlineInit(prompt, "");
}

/**
 * Reads line intelligently w/ history, e.g.
 *
 *     // see ~/.foo_history
 *     main() {
 *         char *line;
 *         while ((line = bestlineWithHistory("IN> ", "foo"))) {
 *             printf("OUT> %s\n", line);
 *             free(line);
 *         }
 *     }
 *
 * @param prompt is printed before asking for input if we have a term
 *     and this may be set to empty or null to disable and prompt may
 *     contain ansi escape sequences, color, utf8, etc.
 * @param prog is name of your app, used to generate history filename
 *     however if it contains a slash / dot then we'll assume prog is
 *     the history filename which as determined by the caller
 * @return chomped allocated string of read line or null on eof/error
 */
char *bestlineWithHistory(const char *prompt, const char *prog) {
    char *line;
    struct abuf path;
    const char *a, *b;
    abInit(&path);
    if (prog) {
        if (strchr(prog, '/') || strchr(prog, '.')) {
            abAppends(&path, prog);
        } else {
            b = "";
            if (!(a = getenv("HOME"))) {
                if (!(a = getenv("HOMEDRIVE")) || !(b = getenv("HOMEPATH"))) {
                    a = "";
                }
            }
            if (*a) {
                abAppends(&path, a);
                abAppends(&path, b);
                abAppendw(&path, '/');
            }
            abAppendw(&path, '.');
            abAppends(&path, prog);
            abAppends(&path, "_history");
        }
    }
    if (path.len) {
        bestlineHistoryLoad(path.b);
    }
    line = bestline(prompt);
    if (path.len && line && *line) {
        /* history here is inefficient but helpful when the user has multiple
         * repls open at the same time, so history propagates between them */
        bestlineHistoryLoad(path.b);
        bestlineHistoryAdd(line);
        bestlineHistorySave(path.b);
    }
    abFree(&path);
    return line;
}

/**
 * Registers hints callback.
 *
 * Register a hits function to be called to show hits to the user at the
 * right of the prompt.
 */
void bestlineSetHintsCallback(bestlineHintsCallback *fn) {
    hintsCallback = fn;
}

/**
 * Sets free hints callback.
 *
 * This registers a function to free the hints returned by the hints
 * callback registered with bestlineSetHintsCallback().
 */
void bestlineSetFreeHintsCallback(bestlineFreeHintsCallback *fn) {
    freeHintsCallback = fn;
}

/**
 * Sets character translation callback.
 */
void bestlineSetXlatCallback(bestlineXlatCallback *fn) {
    xlatCallback = fn;
}

/**
 * Enables or disables "balance mode".
 *
 * When it is enabled, bestline() will block until parentheses are
 * balanced. This is useful for code but not for free text.
 */
void bestlineBalanceMode(char mode) {
    balancemode = mode;
}

/**
 * Enables or disables "ollama mode".
 *
 * This enables you to type multiline input by putting triple quotes at
 * the beginning and end. For example:
 *
 *     >>> """
 *     .. second line
 *     .. third line
 *     .. """
 *
 * Would yield the string `"\nsecond line\nthird line\n"`.
 *
 * @param mode is 1 to enable, or 0 to disable
 */
void bestlineLlamaMode(char mode) {
    llamamode = mode;
}

/**
 * Enables Emacs mode.
 *
 * This mode remaps CTRL-C so you can use additional shortcuts, like C-c
 * C-s for slurp. By default, CTRL-C raises SIGINT for exiting programs.
 */
void bestlineEmacsMode(char mode) {
    emacsmode = mode;
}

