// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/arena.h"

DEFINE_TUPLE2(Strs, i32);

// Tabulate works similar to go's tabwriter: it finds a portion of code
// with the same number of columns, then it inserts spaces, so that columns
// start at the same position and look visually alligned. It uses StrMonoWidth
// to compute cell width.
Strs Tabulate(Arena *a, Strss rows);

T2(Strs, i32) RenderValueAndDescription(
    Arena *a, Str2s rows, i32 targetWidth, i32 targetHeight
);

