// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "vm/type_error.h"

Error mkVMError(VM *vm, Bytes b, Error writeErr) {
    if (writeErr.tab) {
        free(b.a);
        return writeErr;
    }
    assert(b.len <= 4096);

    struct VMError *err = (void *)b.a;
    err->refCounter = 1;
    err->size = b.cap / ValueSize - 1;
    err->msgLen = b.len - offsetof(struct VMError, msg);

    return MkIface(VMError, err);
}

static void vmError(void *self, Writer w) {
    struct VMError *err = self;
    Str s = { err->msg, err->msgLen };
    FREE(FPuts(s, w));
}

static void vmErrorFree(void *self) {
    VRelease(ErrorToValue(NULL, (Error){ &VMError, self }));
}

IMPLEMENT_CUSTOM(Error, VMError, struct VMError)
    .Error = vmError,
    .Free = vmErrorFree,
END_IMPLEMENT

static void vmStackTraceError(void *self, Writer w) {
    struct VMStackTrace *st = self;
    ICALL(st->err, Error, w);
}

static bool vmStackTraceIs(Error self, Error target) {
    struct VMStackTrace *st = self.self;
    return ErrEq(st->err, target);
}

static Error vmStackTraceUnwrap(void *self) {
    struct VMStackTrace *st = self;
    return st->err;
}

static void vmStackTraceFree(void *self) {
    struct VMStackTrace *st = self;
    FREE(st->err);
    free(self);
}

IMPLEMENT_CUSTOM(Error, VMStackTraceError, struct VMStackTrace)
    .Error = vmStackTraceError,
    .Is    = vmStackTraceIs,
    .Unwrap = vmStackTraceUnwrap,
    .Free  = vmStackTraceFree,
END_IMPLEMENT

Error MkStackTrace(VM *vm, Error wrapped) {
    Values values = ZValues(vm->zone, 64 - 1);
    for (;;) {
        values.len = 2;
        VMStackTrace(vm, &values);
        if (values.len < values.cap) {
            break;
        } else {
            APPEND(values, MkNull);
        }
    }

    struct VMStackTrace *st = (void *)values.a;
    st->refCounter = 1;
    st->size = values.cap - 1;
    st->used = values.len - 2;
    st->err = wrapped;
    return MkIface(VMStackTraceError, st);
}

Error vErrorFormat(Value v, struct Format fmt, Writer w) {
    struct VMError *err = (void *)v.ref.ptr;
    Str s = { err->msg, err->msgLen };
    return FPuts(s, w);
}

Error vErrorPretty(Value v, RichBlock b) {
    struct VMError *err = (void *)v.ref.ptr;
    Str s = { err->msg, err->msgLen };
    return RichPrint(b, STR_STYLE, F(.verb='q'), s, ":", FMT_STYLE, "error");
}

Error vStaticErrorFormat(Value v, struct Format fmt, Writer w) {
    Str *msg = (void *)v.staticPtr.ptr;
    assert(msg && msg->len > 0 && msg->len <= 4096);
    return FPuts(*msg, w);
}

Error vStaticErrorPretty(Value v, RichBlock b) {
    Str *msg = (void *)v.staticPtr.ptr;
    assert(msg && msg->len > 0 && msg->len <= 4096);
    return RichPrint(b, STR_STYLE, F(.verb='q'), *msg, ":", FMT_STYLE, "error");
}

Value ErrorToValue(VM *vm, CONSUME Error err) {
    if (err.tab == &StaticError) {
        Str *staticMsg = CAST(err, StaticError);
        return (Value){.staticPtr = {
            .hdr = { .tag = VTPlain, .type = VStaticError },
            .ptr = staticMsg,
        }};
    }
    if (err.tab == &VMError) {
        struct VMError *body = CAST(err, VMError);
        return (Value){.ref = {
            .hdr = VTSPlainHdr(VError),
            .data = body->msgLen,
            .ptr = (void *)body,
        }};
    }
    if (err.tab == &VMStackTraceError) {
        struct VMStackTrace *st = CAST(err, VMStackTraceError);
        Error out = st->err;
        st->err = NoError;
        FREE(err);
        return ErrorToValue(vm, out);
    }
    if (!err.tab) {
        return MkNull;
    }

    Value v = ErrorToValue(vm, MkVMError(vm, err));
    FREE(err);
    return v;
}
