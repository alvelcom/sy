// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "vm/value.h"
#include "vm/vm.h"

typedef struct ALIGN32 {
    STORED_HEADER;

    ThreadControl tc;
    VM vm;
    MemValue func;

    // for redirects
    MemValue input;
    MemValue output;
} SCoProc;

Value MkCoProc(VM *vm, Value CONSUME func, Value CONSUME input, Value CONSUME output);

IMPLEMENT_PROTO(Freer, VCoProcFreer,    Stored);
IMPLEMENT_PROTO(Freer, VCoProcFreerDec, Stored);
