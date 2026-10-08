// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "ast/ast.h"

NodeStmts SyParse(
    Arena *a, Str src, Lexems lexems, SourcePos offset, SourceErrors *fe
);

NodeStmts SyREPLParse(
    Arena *a, Str src, Lexems lexems, SourcePos offset, SourceErrors *fe
);
