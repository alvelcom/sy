// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/io.h"
#include "core/sync.h"

typedef struct SyncWriter {
    Writer  w;
    NSyncMu mu;
} SyncWriter;

IMPLEMENT_PROTO(DirectWriter, SyncDirectWriter, SyncWriter);
