// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "vm/value.h"

typedef Value (*UnaOperation)(Zone *z, Value CONSUME a);
typedef Value (*BinOperation)(Zone *z, Value CONSUME a, Value CONSUME b);
typedef Error (*MutOperation)(Zone *z, MemValue     *m, Value CONSUME b);

UnaOperation LookupUnaOperaton(u16 op, ValueType a);
BinOperation LookupBinOperaton(u16 op, ValueType a, ValueType b);
MutOperation LookupMutOperaton(u16 op, ValueType a, ValueType b);

