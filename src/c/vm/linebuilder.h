// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "vm/stream.h"

typedef struct {
    Bytes  text; // Part of Writer interface
    Values lines;
    isize  processed;

    Zone *zone;
    Sink *sink;
} LineBuilder;

IMPLEMENT_PROTO(Writer, LineBuilderWriter, LineBuilder);

Writer InitLineBuilder(LineBuilder *lb, Zone *z, Sink *sink);
Error  FinalizeLineBuilder(LineBuilder *lb);

