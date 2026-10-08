// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "vm/vm.h"

struct ALIGN32 VMError {
    STORED_HEADER;

    i32 msgLen;
    alignas(ValueSize) char msg[];
};

struct ALIGN32 VMStackTrace {
    STORED_HEADER;
    i32 used;

    Error err;
    MemValue stack[];
};

static_assert(sizeof(struct VMStackTrace)  == 2*ValueSize);

IMPLEMENT_PROTO(Error, VMError, struct VMError);
IMPLEMENT_PROTO(Error, VMStackTraceError, struct VMStackTrace);

#define MkVMError(vm, ...) ({                               \
    Bytes _mvme_bytes = ZBytes(vm->zone, 128 - ValueSize);  \
    _mvme_bytes.len = offsetof(struct VMError, msg);        \
    Error _mvme_err = FPrint(                               \
        MkIface(BytesWriter, &_mvme_bytes),                 \
        __VA_ARGS__                                         \
    );                                                      \
    MkStackTrace(vm, mkVMError(vm, _mvme_bytes, _mvme_err));\
})

#define MkVMErrorf(vm, fmt, ...) ({                         \
    Bytes _mvme_bytes = ZBytes(vm->zone, 128 - ValueSize);  \
    _mvme_bytes.len = offsetof(struct VMError, msg);        \
    Error _mvme_err = FPrintf(                              \
        MkIface(BytesWriter, &_mvme_bytes),                 \
        fmt, ##__VA_ARGS__                                  \
    );                                                      \
    MkStackTrace(vm, mkVMError(vm, _mvme_bytes, _mvme_err));\
})

Error mkVMError(VM *vm, Bytes b, Error writeErr) __attribute__((cold));

Value ErrorToValue(VM *vm, Error err);
Error MkStackTrace(VM *vm, Error wrapped);

