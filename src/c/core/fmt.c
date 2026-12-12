// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <inttypes.h>
#include <stdarg.h>
#include <string.h>
#include <stdio.h>

#if __has_feature(address_sanitizer)
#   include <sanitizer/asan_interface.h>
#endif

#include "core/buffered_io.h"
#include "core/bytes.h"
#include "core/defer.h"
#include "core/fmt.h"
#include "core/reflection.h"
#include "core/strbuf.h"
#include "core/unicode.h"

i32 globalTraceLevel = 0;

TYPE_INFO_IFACE(Formatter);

const Str spaces = S(
    "                                                  "
    "                                                  "
    "                                                  "
    "                                                  "
    "                                                  "
);

static Error pad(i32 n, Writer w);

static bool shouldEscapeChar(u8 c) {
    return c < 0x20 || c == '"' || c == '\\';
}

Error EscapeChar(u8 c, Writer w) {
    Bytes b = LOCAL(Bytes, 16);
    switch (c) {
    case '"':  b = B("\\\""); break;
    case '\\': b = B("\\\\"); break;
    case '\n': b = B("\\n");  break;
    case '\r': b = B("\\r");  break;
    case '\t': b = B("\\t");  break;
    case '\e': b = B("\\e");  break;
    case '\b': b = B("\\b");  break;
    default:
        b.len = snprintf(b.a, b.cap, "\\x%02x", (unsigned char)c);
    }

    return FPut(b, w);
}

Error EscapeBytes(Bytes in, Writer w) {
    for (isize begin = 0; begin < in.len; ) {
        isize end = begin;
        for (; end < in.len && !shouldEscapeChar(in.a[end]); end++);

        if (begin != end) {
            TRY(ICALL(w, Write, SUBSLICE(in, begin, end)));
            begin = end;
        }

        if (begin >= in.len) {
            break;
        }

        Error err = EscapeChar(in.a[begin], w);
        if (err.tab) {
            return err;
        }
        begin++;
    }
    return NoError;
}

static Error escapeWrite(void *self, Bytes in, isize *written) {
    Writer *sink = self;
    if (written) *written += in.len;
    return EscapeBytes(in, *sink);
}

IMPLEMENT_CUSTOM(DirectWriter, EscapeWriter, Writer)
    .selfTI = &WriterTI,
    .Write = escapeWrite,
END_IMPLEMENT

Error JSONEscapeBytes(Bytes in, Writer w) {
    for (isize begin = 0; begin < in.len; ) {
        isize end = begin;
        for (; end < in.len && !shouldEscapeChar(in.a[end]); end++);

        if (begin != end) {
            TRY(ICALL(w, Write, SUBSLICE(in, begin, end)));
            begin = end;
        }

        if (begin >= in.len) {
            break;
        }

        Bytes esc = LOCAL(Bytes, 6);
        switch (in.a[begin]) {
        case '\"': esc = B("\\\""); break;
        case '\\': esc = B("\\\\"); break;
        case '/':  esc = B("\\/");  break;
        case '\b': esc = B("\\b");  break;
        case '\f': esc = B("\\f");  break;
        case '\n': esc = B("\\n");  break;
        case '\r': esc = B("\\r");  break;
        case '\t': esc = B("\\t");  break;
        default:
            FPrintf(
                MkIface(FixedBytesWriter, &esc),
                "\\u%04X", (unsigned char)in.a[begin]
            );
        }
        FPut(esc, w);
        begin++;
    }
    return NoError;
}

static Error jsonEscapeWrite(void *self, Bytes in, isize *written) {
    Writer *sink = self;
    if (written) *written += in.len;
    return JSONEscapeBytes(in, *sink);
}

IMPLEMENT_CUSTOM(DirectWriter, JSONEscapeWriter, Writer)
    .selfTI = &WriterTI,
    .Write = jsonEscapeWrite,
END_IMPLEMENT

Error ShellEscapeBytes(Bytes in, bool sy, Writer w) {
    static const Str safeChars = S("_+-/%:=@,.");
    bool safe = true;
    for (isize i = 0; i < in.len; ) {
        rune r = StrNextRune(BytesToStr(in), &i);
        UnicodeCategory cat = RuneGeneralCategory(r);
        if (cat == UnicodeL || cat == UnicodeM || cat == UnicodeN) {
            continue;
        }
        if (r < 128 && -1 != StrIndexByte(safeChars, r)) {
            continue;
        }
        safe = false;
        break;
    }
    if (safe) {
        return FPut(in, w);
    }

    TRY(FPutLit("\"", w));

    Bytes tmp = LOCAL(Bytes, 1);
    tmp.len = 1;
    for (isize i = 0; i < in.len; i++) {
        switch (in.a[i]) {
        case '{':
            if (!sy) {
                tmp.a[0] = '{';
                TRY(FPut(tmp, w));
                continue;
            }
            /* fallthrough */
        case '$': case '`': case '"': case '\\':
            TRY(FPutLit("\\", w));
            /* fallthrough */
        default:
            tmp.a[0] = in.a[i];
            TRY(FPut(tmp, w));
        }
    }

    return FPutLit("\"", w);
}

// FormatParse expect to receive a part of the format string right after %, it
// then parses a format command and creates struct Format out of it.
// If `consumed` is not NULL, FormatParse will put format command's length into
// it. The length shouldn't be more 32 bytes.
struct Format FormatParse(const char *in, i32 *consumed) {
    struct Format out = {.width = -1, .precision = -1, 0};

    i32 i = 0;
    for (; *in && i < 32; in++, i++) {
        switch (*in) {
        case ' ': out.space = true; continue;
        case '-': out.minus = true; continue;
        case '+': out.plus  = true; continue;
        case '#': out.hash  = true; continue;
        case '0': out.zero  = true; continue;
        case '~': out.approx= true; continue;
        }
        break;
    }

    for (; *in && i < 32; in++, i++) {
        switch (*in) {
        case '0' ... '9':
            if (out.width == -1) {
                out.width = 0;
            }
            out.width *= 10;
            out.width += *in - '0';
            continue;
        }
        break;
    }

    if (*in == '.') {
        in++; i++;
        for (; *in && i < 32; in++, i++) {
            switch (*in) {
            case '0' ... '9':
                if (out.precision == -1) {
                    out.precision = 0;
                }
                out.precision *= 10;
                out.precision += *in - '0';
                continue;
            }
            break;
        }
    }

    for (; *in && i < 32; in++, i++) {
        switch (*in) {
        case 'y': out.y = true; continue;
        case 'z': out.z = true; continue;
        case 'l': out.l = true; continue;
        case 'D': out.dec++;    continue;
        }
        break;
    }

    out.verb = *in;
    if (consumed) {
        *consumed = i + 1;
    }
    return out;
}

static void appendFormatFlags(Writer w, struct Format fmt) {
    if (fmt.hash)  APPEND_LOCAL(*w.self, '#');
    if (fmt.zero)  APPEND_LOCAL(*w.self, '0');
    if (fmt.minus) APPEND_LOCAL(*w.self, '-');
    if (fmt.plus)  APPEND_LOCAL(*w.self, '+');
    if (fmt.space) APPEND_LOCAL(*w.self, ' ');
    if (fmt.width != -1)     FPrintf(w,  "%d", fmt.width);
    if (fmt.precision != -1) FPrintf(w, ".%d", fmt.precision);
}




Error FormatI64(Writer w, struct Format fmt, i64 x) {
    Bytes format = LOCAL(Bytes, 32); // 32 should be enough for a format
    APPEND_LOCAL(format, '%');
    appendFormatFlags(MkIface(FixedBytesWriter, &format), fmt);
    APPEND_LOCAL(format, 'l');
    if (sizeof(long int) == 4) {
        APPEND_LOCAL(format, 'l');
    }
    switch (fmt.verb) {
    default:
        fmt.verb = 'd';
    case 'o': case 'u': case 'x': case 'X': case 'd':
    }
    APPEND_LOCAL(format, (u8)fmt.verb);
    APPEND_LOCAL(format, '\0');

    Bytes empty = SLICE_UNUSED(*w.self);
    if (likely(empty.len)) {
        i32 len = snprintf(empty.a, empty.len, format.a, x);
        if (likely(len != -1 && empty.len > len)) {
            w.self->len += len;
            return NoError;
        }
    }

    char buf[128];
    Bytes b = { buf };
    b.len = snprintf(buf, sizeof(buf), format.a, x);
    return ICALL(w, Write, b);
}

Error FormatU64(Writer w, struct Format fmt, u64 x) {
    Bytes empty = SLICE_UNUSED(*w.self);
    i32 len = snprintf(empty.a, empty.len, "%" PRIu64, x);
    if (likely(len != -1 && empty.len > len)) {
        w.self->len += len;
        return NoError;
    }

    char buf[128];
    Bytes b = { buf };
    b.len = snprintf(buf, sizeof(buf), "%" PRIu64, x);
    return ICALL(w, Write, b);
}

static i32 trimFloat(Bytes s) {
    while (s.len > 0 && LAST(s) == '0') s.len--;
    if (s.len > 0 && LAST(s) == '.') s.len--;
    return s.len;
}

Error FormatF64(Writer w, struct Format fmt, f64 x) {
    Bytes format = LOCAL(Bytes, 32); // 32 should be enough for a format
    APPEND_LOCAL(format, '%');
    appendFormatFlags(MkIface(FixedBytesWriter, &format), fmt);
    if (!fmt.verb || fmt.verb == 'v') {
        fmt.verb = 'f';
    }
    APPEND_LOCAL(format, (u8)fmt.verb);
    APPEND_LOCAL(format, '\0');

    Bytes space = SLICE_UNUSED(*w.self);
    i32 len = snprintf(space.a, space.len, format.a, x);
    if (likely(len != -1 && space.len > len)) {
        if (fmt.verb == 'f' && fmt.approx) {
            space.len = len;
            len = trimFloat(space);
        }
        w.self->len += len;
        return NoError;
    }

    assert(len < 1000);
    Bytes b = { alloca(len + 1) };
    b.len = snprintf(b.a, len + 1, format.a, x);
    if (fmt.approx) {
        b.len = trimFloat(b);
    }
    return ICALL(w, Write, b);
}

Error FormatBool(Writer w, struct Format fmt, bool b) {
    Bytes bytes = b ? B("true") : B("false");
    return ICALL(w, Write, bytes);
}

Error FormatStr(Writer w, struct Format fmt, Str s) {
    if (fmt.verb == 'q') {
        TRY(FPutLit("\"", w));
        TRY(EscapeBytes(StrToBytes(s), w));
        TRY(FPutLit("\"", w));
    } else {
        TRY(FPuts(s, w));
    }

    if (fmt.width == 0) {
        return NoError;
    }
    isize width = StrMonoWidth(s) + (fmt.verb == 'q' ? 2 : 0);
    return pad((i32)MAX((isize)0, fmt.width - width), w);
}

Error FormatCStr(Writer w, struct Format fmt, const char *s) {
    return FPuts(InplaceStr(s), w);
}

Error FormatIface(Writer w, struct Format fmt, Interface i) {
    if (!i.tab) {
        return FPutLit("null", w);
    }
    assert(i.tab->ifaceTI);
    assert(i.tab->ifaceTI->ifaceTI == &TITI);

    if (fmt.verb == 'w') {
        Error e = AS(i, Error);
        if (e.tab) {
            ICALL(e, Error, w);
            return NoError;
        }
    }

    if (!i.tab->selfTI) {
        if (fmt.verb == 't') {
            return UNTIL_ERROR(
                FPutLit("interface ", w),
                FPuts(i.tab->ifaceTI->name, w)
            );
        } else if (fmt.verb == 'T') {
            return UNTIL_ERROR(
                FPutLit("??? as ", w),
                FPuts(i.tab->ifaceTI->name, w)
            );
        } else {
            return FPrintf(w, "(%s){%p, %p}", i.tab->ifaceTI->name, i.tab, i.self);
        }
    }

    assert(i.tab->selfTI->ifaceTI == &TITI);
    if (fmt.verb == 't') {
        return FPuts(i.tab->selfTI->name, w);
    } else if (fmt.verb == 'T') {
        return UNTIL_ERROR(
            FPuts(i.tab->selfTI->name, w),
            FPutLit(" as ", w),
            FPuts(i.tab->ifaceTI->name, w)
        );
    }

    Formatter formatter = AS(i, Formatter);
    if (formatter.tab) {
        return ICALL(formatter, Format, fmt, w);
    }

    return TypeInfoPrint(i.tab->selfTI, i.self, fmt, w);
}

void Printf(const char *restrict fmt, ...) {
    DECL_BUF_WRITER(buf, StdOut, 512);

    va_list ap;
    va_start(ap, fmt);
    Error err = FVPrintf(buf, fmt, ap);
    va_end(ap);

    if (err.tab) {
        Error err2 = FPrintf(buf, "Printf error: %w\n", err);
        FREE(err);
        FREE(err2);
    }
}

Error FPrintf(Writer w, const char *restrict fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    Error out = FVPrintf(w, fmt, ap);
    va_end(ap);
    return out;
}

Str APrintf(Arena *a, const char *restrict fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    Str out = AVPrintf(a, fmt, ap);
    va_end(ap);
    return out;
}

Str AVPrintf(Arena *a, const char *restrict fmt, va_list ap) {
    Arena tmp = {};
    char buf[512];
    ArenaAddSpan(&tmp, buf, sizeof(buf));
    defer { FreeArena(&tmp); }

    StrBufChain chain = { .arena = &tmp };
    FVPrintf(MkIface(StrBufChainWriter, &chain), fmt, ap);

    return StrBufChainToStr(a, &chain);
}

void EPrintf(const char *restrict fmt, ...) {
    DECL_LINEBUF_WRITER(buf, StdErr, 512);

    va_list ap;
    va_start(ap, fmt);
    Error err = FVPrintf(buf, fmt, ap);
    va_end(ap);

    FREE(err);
}

void DPrintf(const char *restrict fmt, ...) {
    DECL_LINEBUF_WRITER(buf, StdDebug, 512);

    va_list ap;
    va_start(ap, fmt);
    Error err = FVPrintf(buf, fmt, ap);
    va_end(ap);

    FREE(err);
}

Error FRepeat(Str str, i32 n, Writer w) {
    for (i32 i = 0; i < n; i++) {
        Error err = FPuts(str, w);
        if (err.tab) {
            return err;
        }
    }
    return NoError;
}

static Error pad(i32 n, Writer w) {
    if (n <= 0) {
        return NoError;
    }
    for (i32 i = 0; i < n/spaces.len; i++) {
        TRY(FPuts(spaces, w));
    }
    if (n % spaces.len) {
        return FPuts(((Str){ spaces.a, n % spaces.len }), w);
    }
    return NoError;
}

Error FVPrintf(Writer w, const char *restrict fmt, va_list ap) {
    bool needFlush = false;

    const char *begin = fmt;
    while (*begin) {
        const char *end = strchr(begin, '%');
        if (end == NULL) {
            return FPuts(InplaceStr(begin), w);
        }
        if (begin != end) {
            Error err = ICALL(w, Write, (Bytes){(char *)begin, end-begin});
            if (err.tab) {
                return err;
            }
            begin = end;
        }
        if (*begin != '%') {
            continue;
        }
        begin++;
        if (*begin == '%') {
            Error err = FPutLit("%", w);
            if (err.tab) {
                return err;
            }
            begin++;
            continue;
        }

        i32 len = 0;
        struct Format format = FormatParse(begin, &len);
        begin += len;

        Bytes tmp = LOCAL(Bytes, 128);
        switch (format.verb) {
            default: {
               Interface i = va_arg(ap, Interface);
               TRY(FormatIface(w, format, i));
               continue;
            }
            case 's': case 'q': {
                Bytes out = {};
                assert(format.l == 0); // not implemented
                if (format.z) {
                    out.a = va_arg(ap, char *);
                    if (format.precision) {
                        out.len = strnlen(out.a, format.precision);
                    } else {
                        out.len = strlen(out.a);
                    }
                } else if (format.y) {
                    out = va_arg(ap, Bytes);
                } else {
                    Str s = va_arg(ap, Str);
                    out = StrToBytes(s);
                }
                if (out.len == -1) {
                    out = B("<invalid string>");
                }

                Bytes tmpBuf = {};
                defer { free(tmpBuf.a); }
                if (format.verb == 'q') {
                    BytesWrite(&tmpBuf, B("\""));
                    EscapeBytes(out, MkIface(BytesWriter, &tmpBuf));
                    BytesWrite(&tmpBuf, B("\""));
                    out = tmpBuf;
                }

                if (format.precision > 0 && format.precision < out.len) {
                    out.len = format.precision;
                }
                i32 padding = (i32)format.width - (i32)out.len;

                if (!format.minus) TRY(pad(padding, w));
                TRY(ICALL(w, Write, out));
                if (format.minus) TRY(pad(padding, w));

                continue;
            }
            case 'p': {
                Bytes tmpFmt = LOCAL(Bytes, 32); // 32 should be enough for
                                                 // a format to fit in
                APPEND_LOCAL(tmpFmt, '%');
                appendFormatFlags(MkIface(FixedBytesWriter, &tmpFmt), format);
                APPEND_LOCAL(tmpFmt, 'p');
                APPEND_LOCAL(tmpFmt, '\0');
                tmp.len = snprintf(tmp.a, tmp.cap, tmpFmt.a, va_arg(ap, void *));
                break;
            }
            case 'd': case 'u': case 'b': case 'o': case 'x': case 'X': {
                Bytes tmpFmt = LOCAL(Bytes, 32); // 32 should be enough for
                                                 // a format to fit in
                APPEND_LOCAL(tmpFmt, '%');
                appendFormatFlags(MkIface(FixedBytesWriter, &tmpFmt), format);
                APPEND_LOCAL(tmpFmt, 'l');
                assert(sizeof(int) == 4);
                if (sizeof(long int) == 4) {
                    APPEND_LOCAL(tmpFmt, 'l');
                }
                APPEND_LOCAL(tmpFmt, (u8)format.verb);
                APPEND_LOCAL(tmpFmt, '\0');

                u64 arg = 0;
                if ((format.z && sizeof(void *) == 8) || format.l) {
                    arg = va_arg(ap, u64);
                } else if (format.verb == 'd') {
                    arg = va_arg(ap, i32);
                } else {
                    arg = va_arg(ap, u32);
                }

                tmp.len = snprintf(tmp.a, tmp.cap, tmpFmt.a, arg);
                break;
            }
            case 'f': case 'e': case 'E': {
                double arg = va_arg(ap, double);
                tmp.len = 0;
                TRY(FormatF64(MkIface(FixedBytesWriter, &tmp), format, arg));
                break;
            }
            case 'c': {
                rune r = va_arg(ap, rune);
                TRY(FPutRune(r, w));
                continue;
            }
            case 'C': {
                rune c = va_arg(ap, rune);

                Bytes tmp2 = LOCAL(Bytes, 32);
                if (c > 128 || !shouldEscapeChar((u8)c)) {
                    tmp2.len = snprintf(tmp2.a, tmp2.cap, "%lc", c);
                } else {
                    EscapeChar((u8)c, MkIface(BytesWriter, &tmp2));
                }

                Bytes tmpFmt = LOCAL(Bytes, 32);
                APPEND_LOCAL(tmpFmt, '%');
                format.precision = -1;
                appendFormatFlags(MkIface(FixedBytesWriter, &tmpFmt), format);
                APPEND_LOCAL(tmpFmt, '.');
                APPEND_LOCAL(tmpFmt, '*');
                APPEND_LOCAL(tmpFmt, 's');
                APPEND_LOCAL(tmpFmt, '\0');

                tmp.len = snprintf(tmp.a, tmp.cap, tmpFmt.a, tmp2.len, tmp2.a);
                break;
            }
            case 'U': {
                rune c = va_arg(ap, rune);
                tmp.len = snprintf(tmp.a, tmp.cap, "U-%04x", c);
                break;
            }
        }

        TRY(FPut(tmp, w));
    }

    return needFlush ? ICALL(w, Flush) : NoError;
}

Error FJoin(Writer w, Strs strs, Str join) {
    for (i32 i = 0; i < strs.len; i++) {
        if (i) {
            TRY(FPuts(join, w));
        }
        TRY(FPuts(strs.a[i], w));
    }
    return NoError;
}

static Error strsFormat(void *self, struct Format, Writer w) {
    Strs *s = self;
    return FJoin(w, *s, S(" "));
}

IMPLEMENT(Formatter, Strs)
    .Format = strsFormat,
END_IMPLEMENT

void Panicf(const char *restrict fmt, ...) {
    {
        DECL_BUF_WRITER(buf, MkFDForceWriter(2), 512);

        FPutLit("\n", buf);
        va_list ap;
        va_start(ap, fmt);
        FVPrintf(buf, fmt, ap);
        va_end(ap);
        FPutLit("\n", buf);
    }

#   if __has_feature(address_sanitizer)
        __sanitizer_print_stack_trace();
#   endif

    __builtin_trap();
}

Error FPutRune(rune r, Writer w) {
    Bytes space = SLICE_UNUSED(*w.self);
    if (likely(space.len >= 4)) {
        FixedBytesAppendRune(w.self, r);
        return NoError;
    } else {
        Bytes buf = LOCAL(Bytes, 16);
        FixedBytesAppendRune(&buf, r);
        return FPut(buf, w);
    }
}

