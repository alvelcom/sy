// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/defer.h"
#include "core/reflection.h"
#include "core/sync_io.h"

TYPE_INFO_FIELDS(SyncWriter)
    TIFIELD(SyncWriter, w,  &WriterTI),
    TIFIELD(SyncWriter, mu, &NSyncMuPtrTI),
END_TYPE_INFO_FIELDS

static Error syncWrite(void *self, Bytes data, isize *written) {
    SyncWriter *sw = self;
    NSyncMuLock(&sw->mu);
    defer { NSyncMuUnlock(&sw->mu); }

    if (written) *written += data.len;
    return ICALL(sw->w, Write, data);
}

IMPLEMENT_CUSTOM(DirectWriter, SyncDirectWriter, SyncWriter)
    .selfTI = &SyncWriterTI,
    .Write = syncWrite,
END_IMPLEMENT
