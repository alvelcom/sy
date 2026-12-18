// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "vm/stream.h"

struct SourceReader {
    Bytes out;

    Bytes    buf;
    Source  *src;
    MemValue current;
    isize    curOffset;
};

IMPLEMENT_PROTO(Reader, SourceReader, struct SourceReader);

void InitSourceReader(struct SourceReader *sr, Bytes buf, Source *src);
void FinalizeSourceReader(struct SourceReader *sr);
