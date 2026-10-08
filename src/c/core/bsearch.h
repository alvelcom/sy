// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

/*
 * BSearch is an index data structure to optimize of binary search
 * in sorted arrays.
 *
 * The idea is to store a implicit static B+-Tree and use it to
 * pinpoint an actual location in a sorted array. This is similar to
 * https://en.algorithmica.org/hpc/data-structures/s-tree/
 *
 * A normal binary search makes `log2 N` memory look ups to find
 * an entry. Modern computer memory usually does loads in 64 or
 * 128 bytes, so even thought binary search looks for a 4 byte
 * integer, CPU will load 64 bytes for each look up and 60 will
 * be 'wasted'.
 *
 * With BSearch, it becomes `log 17` memory look ups, which is
 * about 5 times fewer memory look ups.
 */
#pragma once

#include "core/prelude.h"

typedef struct ALIGN128 { u32 key[16]; } BSearchU32Node;
DEFINE_SLICE(BSearchU32Node, BSearchU32);

// BSearchU32Lookup finds the first index, where value is equal or greather
// than the target. It returns (index, value) pair or (0, 0), if not found.
T2(i32, u32) BSearchU32Lookup(BSearchU32 bheap, u32 target);

