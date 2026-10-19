// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/arena.h"

ZStr BinaryFolder(Arena *a);

// PathJoin takes an two paths and joins them. The first must be an absolute
// path in a canonical form, the second can be in any form. The returned string
// is NULL-terminated, hence can be directly used in system calls. PathJoin is
// a pure function and it doesn't know about symbolic links.
ZStr PathJoin(Arena *a, Str abs, Str rel);

Str PathBasename(Str path, Str suffix);
