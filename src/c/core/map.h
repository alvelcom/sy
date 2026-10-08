// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

typedef struct {
    uint keys;
    uint size;
    MapStrSlots *slots;
} MapStr;

void MapStrSet(MapStr *map, Str key, Freer value) {
}
