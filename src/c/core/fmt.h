// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include <stdarg.h>

#include "core/io.h"
#include "core/macro.h"
#include "core/str.h"
#include "core/struct_format.h"

struct Format FormatParse(const char *in, i32 *consumed);

// Formatter converts itself into a text and writes into w
INTERFACE(Formatter)
    Error (*Format)(void *self, struct Format fmt, Writer w);
END_INTERFACE

Error FormatIface(Writer w, struct Format fmt, Interface i);
Error FormatF64  (Writer w, struct Format fmt, f64 x);
Error FormatI64  (Writer w, struct Format fmt, i64 x);
Error FormatU64  (Writer w, struct Format fmt, u64 x);
Error FormatStr  (Writer w, struct Format fmt, Str s);
Error FormatCStr (Writer w, struct Format fmt, const char *s);
Error FormatBool (Writer w, struct Format fmt, bool x);

// EscapeStr takes a string and escapes suitably for double quotes
Error EscapeBytes(Bytes in, Writer w);
Error JSONEscapeBytes(Bytes in, Writer w);
Error ShellEscapeBytes(Bytes in, bool sy, Writer w);
IMPLEMENT_PROTO(DirectWriter, JSONEscapeWriter, Writer);
IMPLEMENT_PROTO(DirectWriter, EscapeWriter, Writer);

Error FRepeat(Str str, i32 n, Writer w);

void   Printf(          const char *restrict fmt, ...);
Error FPrintf(Writer w, const char *restrict fmt, ...);
Str   APrintf(Arena *a, const char *restrict fmt, ...);
void  DPrintf(          const char *restrict fmt, ...);
void  EPrintf(          const char *restrict fmt, ...);

isize  VPrintf(          const char *restrict fmt, va_list ap);
Error FVPrintf(Writer w, const char *restrict fmt, va_list ap);
Str   AVPrintf(Arena *a, const char *restrict fmt, va_list ap);

Error FJoin(Writer w, Strs strs, Str join);
Error FPutRune(rune r, Writer w);

extern const Str spaces;

IMPLEMENT_PROTO(Formatter, StrsFormatter, Strs);

#define PRINTI(x) ({                                        \
    static_assert(sizeof(x) == sizeof(Interface));          \
    static_assert(sizeof((x).tab) == sizeof(void *));       \
    static_assert(sizeof((x).self) == sizeof(void *));      \
    Printf("%zs = %+#1.8i\n", #x, (x));                     \
})

extern i32 globalTraceLevel;
#define FTRACE()                                            \
    FRepeat(S("    "), globalTraceLevel, StdErr);           \
    FPrintf(StdErr, "%zs\n", __FUNCTION__);                 \
    globalTraceLevel++;                                     \
    defer { globalTraceLevel--; };

#define TRACE(fmt, ...)                                     \
    FRepeat(S("    "), globalTraceLevel, StdErr);           \
    FPrintf(StdErr, fmt "\n", ##__VA_ARGS__)

#include "core/reflection.h"
    
static always_inline Interface toIfaceI64(void **space, i64 in) {
    typeof(in) *ptr = *space;
    *space += sizeof(in);
    *ptr = in;
    return MkSIface(i64TI, ptr);
}

static always_inline Interface toIfaceI32(void **space, i32 in) {
    typeof(in) *ptr = *space;
    *space += sizeof(in);
    *ptr = in;
    return MkSIface(i32TI, ptr);
}

static always_inline Interface toIfaceStr(void **space, Str in) {
    typeof(in) *ptr = *space;
    *space += sizeof(in);
    *ptr = in;
    return MkSIface(StrTI, ptr);
}

static always_inline Interface toIfaceCStr(void **space, const char *in) { return MkSIface(CStrTI, (char *)in); }
static always_inline Interface toIfaceIface(void **space, Interface iface) { return iface; }

#define TO_IFACE(arg, in) _Generic(in,      \
        i64 :   toIfaceI64,                 \
        i32 :   toIfaceI32,                 \
        Str :   toIfaceStr,                 \
        char *: toIfaceCStr,                \
        Interface: toIfaceIface             \
    )(arg, in)

#define TO_IFACE_SIZE(arg, in) _Generic(in, \
        char *: 0,                          \
        Interface: 0,                       \
        default: sizeof(in)                 \
    )

#define DECLARE_INTERFACES(name, ...)                                   \
    char  name##Space[ REDUCE(TO_IFACE_SIZE, , 0, PLUS, __VA_ARGS__) ]; \
    void *name##Ptr = name##Space;                                      \
    Interface name##_array[] = {                                        \
        REDUCE(TO_IFACE, &name##Ptr, , COMMA, __VA_ARGS__)              \
    };                                                                  \
    Interfaces name = { name##_array, ARRAY_LEN(name##_array) };

/*
 * FPrint-family macros
 */

typedef struct {
    Writer w;
    struct Format fmt;
    bool needSpace;
} fprintState;

#define FPrint(w, ...) ({                                               \
    fprintState FPrint_state = { w };                                   \
    REDUCE(_FMT_SINGLE, &FPrint_state, NoError, ERR_SEQ, __VA_ARGS__);  \
})

#define FPrintln(w, ...) FPrint(w, __VA_ARGS__, "\n")

#define _FMT_SINGLE(state, in) _Generic(in, \
        i64 :   fprintI64,                  \
        i32 :   fprintI64,                  \
        LONG_XSIZE(isize: fprintI64,)       \
        f64 :   fprintF64,                  \
        Str :   fprintStr,                  \
        Bytes : fprintBytes,                \
        bool:   fprintBool,                 \
        Error:  fprintError,                \
        char *: fprintCStr,                 \
        const char *:     fprintCStr,       \
        Interface: fprintIface,             \
        struct Format:    applyFmt          \
    )(state, in)

#define _FPRINT_TYPE_DECLARE(name, type)                                \
    static always_inline Error                                          \
    fprint##name(fprintState *state, type x) {                          \
        if (state->needSpace) FPutLit(" ", state->w);                   \
        Error err = Format##name(state->w, state->fmt, x);              \
        state->fmt = F();                                     \
        state->needSpace = false;                                       \
        return err;                                                     \
    }

_FPRINT_TYPE_DECLARE(I64, i64);
_FPRINT_TYPE_DECLARE(U64, u64);
_FPRINT_TYPE_DECLARE(F64, f64);
_FPRINT_TYPE_DECLARE(Str, Str);
_FPRINT_TYPE_DECLARE(CStr, const char *);
_FPRINT_TYPE_DECLARE(Bool, bool);
_FPRINT_TYPE_DECLARE(Iface, Interface);

static always_inline Error fprintBytes(fprintState *state, Bytes buf) {
    return FPut(buf, state->w);
}
static always_inline Error fprintError(fprintState *state, Error err) {
    ICALL(err, Error, state->w);
    return NoError;
}

static always_inline Error applyFmt(fprintState *state, struct Format fmt) {
    state->fmt = fmt;
    return NoError;
}
