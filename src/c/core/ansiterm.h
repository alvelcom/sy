// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/io.h"
#include "core/sync.h"

typedef struct {
    DirectReader in;
    DirectWriter out;
    DirectWriter err;

    NSyncMu mtx;

    Bytes outOfOrder;
    Coords lastSize; 
    /* i16 requestedPositions; // how many times a cursor position was requested */
    /* Coords lastCursorPos; // cursor position as reported by terminal */

    duration latency;
} ANSITerm;

extern ANSITerm StdTerm;

int ANSITermInFD(ANSITerm *term);
int ANSITermOutFD(ANSITerm *term);
int ANSITermErrFD(ANSITerm *term);

Coords ANSITermSize(ANSITerm *term);
Coords ANSITermCursor(ANSITerm *term);

u32 ANSITermBGColor(ANSITerm *at);
u32 ANSITermFGColor(ANSITerm *at);

IMPLEMENT_PROTO(DirectReader, ANSITermDirectReader, ANSITerm);
IMPLEMENT_PROTO(DirectWriter, ANSITermOutWriter,    ANSITerm);
IMPLEMENT_PROTO(DirectWriter, ANSITermErrWriter,    ANSITerm);
