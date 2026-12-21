// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "str.h"
#include "interface.h"

// Error is a type for errors. 
INTERFACE_METHODS(Error)
    // The Error method renders this interface into a readable text form.
    void (*Error)(void *self, Writer w);

    Error (*Unwrap)(void *self);
    bool  (*Is)(Error self, Error theOther);

    // Free deallocates the error. Free is optional to implement.
    void (*Free)(void *self);
END_INTERFACE

static inline bool ErrEq(Error err, Error target) {
    if (err.tab == target.tab && err.self == target.self) {
        return true;
    }
    if (err.tab && err.tab->Is) {
        return err.tab->Is(err, target);
    }
    if (err.tab && err.tab->Unwrap) {
        err = ICALL(err, Unwrap);
        return ErrEq(err, target);
    }
    return false;
}

DEFINE_TUPLE2(isize, Error);
DEFINE_TUPLE2(int, Error);
DEFINE_TUPLE2(Str, Error);

#define TRY(op) ({ Error _try_err = (op); if (unlikely(_try_err.tab)) return _try_err; })
#define SHOULD_PASS(op) ({ Error _no_err = (op); if (_no_err.tab) PANICF("%q errored %w", S(#op), _no_err); })

IMPLEMENT_PROTO(Error, errnoError, void);
IMPLEMENT_PROTO(Error, signalError, void);

#define LastErrNo()       ErrNo(errno)
#define ErrNo(number)     ((Error){ &errnoError,  (void *)(intptr_t)(number) })
#define SignalErr(signal) ((Error){ &signalError, (void *)(intptr_t)(signal) })

// ErrSkip returns NoError if `err` is `skip`, otherwise it returns `err`
Error ErrSkip(Error err, Error skip);

IMPLEMENT_PROTO(Error, BreakError, void);
IMPLEMENT_PROTO(Error, StaticError, Str);

extern const Str _errEOF;        
extern const Str _errEnough;     
extern const Str _errInterrupted;
extern const Str _errDeadline;
extern const Str _errBadKey;
extern const Str _errKeyNotFound;
extern const Str _errStop;
extern const Str _errOutOfMemory;
extern const Str _errSyntax;
extern const Str _errSemantics;
extern const Str _errTODO;

#define MkStaticError(str) ((Error){ &StaticError, (void *) (const Str *) &(str) })
#define ErrEOF         MkStaticError(_errEOF)
#define ErrEnough      MkStaticError(_errEnough)      // including EPIPE
#define ErrInterrupted MkStaticError(_errInterrupted) // including EINTR
#define ErrDeadline    MkStaticError(_errDeadline)
#define ErrBadKey      MkStaticError(_errBadKey)
#define ErrKeyNotFound MkStaticError(_errKeyNotFound)
#define ErrStop        MkStaticError(_errStop)        // used for iterators
#define ErrOutOfMemory MkStaticError(_errOutOfMemory)     
#define ErrSyntax      MkStaticError(_errSyntax)     
#define ErrSemantics   MkStaticError(_errSemantics)     
#define ErrTODO        MkStaticError(_errTODO)     
#define NoError        ((Error){})

struct StrError {
    const char *kind; // must be static
    InlineStr   msg;
};
extern const TypeInfo StrErrorTI;
IMPLEMENT_PROTO(Error, StrError, struct StrError);

Error Errorf(const char *kind, const char *fmt, ...) __attribute__((cold));

#define ErrWrapf(err, fmt, ...) ({                          \
    Error _err_out = (err);                                 \
    Error _err_tmp = _err_out;                              \
    if (_err_out.tab) {                                     \
        _err_out = Errorf(                                  \
            "wrap", fmt ": %w", ##__VA_ARGS__, _err_out     \
        );                                                  \
        FREE(_err_tmp);                                     \
    }                                                       \
    _err_out;                                               \
})

IMPLEMENT_PROTO(Error, ErrorsError, Errors);
Error ErrJoin (Error err1, Error err2);
Error ErrJoin3(Error err1, Error err2, Error err3);
Str ErrorKind(Error err);

