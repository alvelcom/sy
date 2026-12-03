// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "core/error.h"
#include "core/fmt.h"
#include "core/io.h"
#include "core/reflection.h"
#include "core/strbuf.h"

TYPE_INFO_IFACE(Error);
TYPE_INFO_SLICE(Error, Errors);

const char GenericEK[] = "generic";

/*
 * errno
 */
#if defined(_GNU_SOURCE) && defined(__GLIBC__)
    static Error errnoFormat(void *self, struct Format fmt, Writer w) {
        int errnum = (int)(intptr_t)self;
        const char *text = strerrordesc_np(errnum);
        return FPuts(InplaceStr(text), w);
    }
#else
    static Error errnoFormat(void *self, struct Format fmt, Writer w) {
        int errnum = (int)(intptr_t)self;
        const char *text = strerror(errnum);
        return FPuts(InplaceStr(text), w);
    }
#endif

static void errnoErrorFunc(void *self, Writer w) {
    FREE(errnoFormat(self, F(), w));
}

const TypeInfo errnoTI = {    
    .ifaceTI = &TITI,
    .selfTI = &errnoTI,         
    .size = 0,
    .align = 0,
    .name = S("errno_t"),
    .Format = errnoFormat,
};
IMPLEMENT_CUSTOM(Error, errnoError, void)
    .selfTI = &errnoTI,
    .Error = errnoErrorFunc
END_IMPLEMENT

/*
 * signals
 */
#if defined(_GNU_SOURCE) && defined(__GLIBC__)
    static Error signalErrorFormat(void *self, struct Format fmt, Writer w) {
        int signal = (int)(intptr_t)self;
        return FPrintf(w, "SIG%zs (code %d)", sigabbrev_np(signal), signal);
    }
#else
    static Error signalErrorFormat(void *self, struct Format fmt, Writer w) {
        int signal = (int)(intptr_t)self;
        return FPrintf(w, "signal %zq (code %d)", strsignal(signal), signal);
    }
#endif

static void signalErrorFunc(void *self, Writer w) {
    FREE(signalErrorFormat(self, F(), w));
}

const TypeInfo signalErrorTI = {    
    .ifaceTI = &TITI,
    .selfTI = &signalErrorTI,         
    .size = 0,
    .align = 0,
    .name = S("int"),
    .Format = signalErrorFormat,
};
IMPLEMENT_CUSTOM(Error, signalError, void)
    .selfTI = &signalErrorTI,
    .Error = signalErrorFunc,
END_IMPLEMENT


Error ErrSkip(Error err, Error skip) {
    Errors *multi = CAST(err, ErrorsError);
    if (multi) {
        i32 j = 0;
        for (i32 i = 0; i < multi->len; i++) {
            Error cur = multi->a[i];
            if (ErrEq(cur, skip)) {
                FREE(cur);
            } else {
                multi->a[j] = cur;
                j++;
            }
        }
        if (j == 0) {
            free(multi);
            return NoError;
        } else if (j == 1) {
            Error out = multi->a[0];
            free(multi);
            return out;
        } else {
            multi->len = j;
            return err;
        }
    }

    if (ErrEq(err, skip)) {
        FREE(err);
        FREE(skip);
        return NoError;
    } else {
        FREE(skip);
        return err;
    }
}

/*
 * Static errors
 */

static void staticError(void *self, Writer w) {
    Str *s = self;
    Bytes msg = { (char *)s->a, s->len };
    FREE(ICALL(w, Write, msg));
}

IMPLEMENT_CUSTOM(Error, StaticError, Str)
    .Error = staticError,
END_IMPLEMENT

const Str _errEOF         = S("end of file");
const Str _errEnough      = S("enough data");
const Str _errInterrupted = S("interrupted");
const Str _errDeadline    = S("deadline has passed");
const Str _errBadKey      = S("bad key");
const Str _errKeyNotFound = S("key is not found");
const Str _errStop        = S("stop");
const Str _errOutOfMemory = S("out of memory");
const Str _errSyntax      = S("syntax error");
const Str _errSemantics   = S("semantics error");
const Str _errTODO        = S("TODO: return proper error");

/*
 * Struct Error
 */

TYPE_INFO_FIELDS_(StrError, struct StrError)
    TIFIELD(struct StrError, kind, &CStrTI),
    TIFIELD(struct StrError, msg,  &InlineStrTI),
END_TYPE_INFO_FIELDS

void errorError(void *self, Writer w) {
    struct StrError *err = self;
    Error writeErr = ICALL(w, Write, (Bytes){ err->msg.a, err->msg.len });
    FREE(writeErr);
}

IMPLEMENT_CUSTOM(Error, StrError, struct StrError)
    .selfTI = &StrErrorTI,
    .Error = errorError,
    .Free = free,
END_IMPLEMENT

Error Errorf(const char *kind, const char *fmt, ...) {
    Bytes buf = LOCAL(Bytes, 256);
    va_list ap;
    va_start(ap, fmt);
    FVPrintf(MkIface(FixedBytesWriter, &buf), fmt, ap);
    va_end(ap);

    isize alloc = ROUNDUP(
        16,
        offsetof(struct StrError, msg) + offsetof(InlineStr, a) + buf.len
    );

    struct StrError *p = aligned_alloc(16, alloc);
    memcpy(p->msg.a, buf.a, buf.len);
    p->msg.len = buf.len;
    p->kind = kind;
    return MkIface(StrError, p);
}

void multiError(void *self, Writer w) {
    Errors errs = *(Errors *)self;
    FPrintf(w, "multiple errors:\n");
    for (i32 i = 0; i < errs.len; i++) {
        FPrintf(w, "  %w\n", IDX(errs, i));
    }
}
void multiFree(void *self) {
    Errors errs = *(Errors *)self;
    for (i32 i = 0; i < errs.len; i++) {
        FREE(IDX(errs, i));
    }
    free(self);
}

IMPLEMENT(Error, Errors)
    .Error = multiError,
    .Free  = multiFree,
END_IMPLEMENT

Error ErrJoin(Error err1, Error err2) {
    if (!err1.tab) { return err2; }
    if (!err2.tab) { return err1; }
    if (ErrEq(err1, err2)) {
        FREE(err2);
        return err1;
    }

    i32 len = 0;
    Errors *errs1 = CAST(err1, ErrorsError);
    len += errs1 ? errs1->len : 1;

    Errors *errs2 = CAST(err2, ErrorsError);
    len += errs2 ? errs2->len : 1;

    struct {
        Errors errs;
        Error arr[];
    } *out = aligned_alloc(16, ROUNDUP(16, sizeof(Errors) + len*sizeof(Error)));

    out->errs = (Errors){ out->arr, 0, len };
    if (errs1) {
        for (i32 i = 0; i < errs1->len; i++) {
            APPEND_LOCAL(out->errs, errs1->a[i]);
        }
        free(errs1);
    } else {
        APPEND_LOCAL(out->errs, err1);
    }
    if (errs2) {
        for (i32 i = 0; i < errs2->len; i++) {
            APPEND_LOCAL(out->errs, errs2->a[i]);
        }
        free(errs2);
    } else {
        APPEND_LOCAL(out->errs, err2);
    }

    return MkIface(ErrorsError, &out->errs);
}

Error ErrJoin3(Error err1, Error err2, Error err3) {
    if (!err1.tab) { return ErrJoin(err2, err3); }
    if (!err2.tab) { return ErrJoin(err1, err3); }
    if (!err3.tab) { return ErrJoin(err1, err2); }

    return ErrJoin(err1, ErrJoin(err2, err3));
}

Str ErrorKind(Error err) {
    if (err.tab && err.tab->Unwrap) {
        err = ICALL(err, Unwrap);
    }

    struct StrError *serr = CAST(err, StrError);
    if (serr) {
        return InplaceStr(serr->kind);
    }
    if (err.tab->selfTI) {
        return err.tab->selfTI->name;
    }
    return S("error");
}
