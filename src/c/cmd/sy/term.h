// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/str.h"

// TermWidth calculates monospace width of the string. The string can have ANSI
// terminal colors and style sequences.
isize TermWidth(Str in, bool *hasWides, bool *hasEscapes);

Str2 TermSplitAt(Str in, usize pos);
Str2 TermSplitBySpace(Str in, usize maxWidth);

// TermUpdateCursor calculates cursor position after printing s
Coords TermUpdateCursor(Coords cursor, i32 screenWidth, Str s);

