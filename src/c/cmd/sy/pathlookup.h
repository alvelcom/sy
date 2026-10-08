// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/arena.h"

typedef struct HashMapExeTable HashMapExeTable;
typedef struct {
    HashMapExeTable *table;
    i8   hashSizeExp;
    Strs names;
} PathCache;

PathCache NewPathCache(Arena *a, Strs dirs);
Str PathLookup(PathCache *cache, Str name);
