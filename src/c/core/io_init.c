// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <fcntl.h>
#include <sys/param.h>
#include <unistd.h>

#include "core/ansiterm.h"
#include "core/buffered_io.h"

static char stdInBuffer[4096];

DirectReader StdIn = MkIface(LockedLineReader, &(struct LockedLineReader){
    .buf.a   = stdInBuffer,
    .buf.cap = sizeof(stdInBuffer),
    .r       = { &FDDirectReader, (void *)(intptr_t)0 },
});

DirectWriter StdOut = { &FDDirectWriter, (void *)(intptr_t)1 };
DirectWriter StdErr = { &FDDirectForceWriter, (void *)(intptr_t)2 };

DirectWriter StdDebug = { &FDDirectWriter, (void *)(intptr_t)-1 };

ANSITerm StdTerm;

static void init() __attribute__((constructor));
static void init() {
    if (isatty(0)) {
        StdTerm.in = MkFDReader(0);
        CAST(StdIn, LockedLineReader)->r = MkIface(
            ANSITermDirectReader, &StdTerm
        );
    }
    if (isatty(1)) {
        StdTerm.out  = MkFDWriter(1);
        StdOut = MkIface(ANSITermOutWriter, &StdTerm);
    }
    if (isatty(2)) {
        StdTerm.err  = MkFDForceWriter(2);
        StdErr = MkIface(ANSITermErrWriter, &StdTerm);
    }

    int fd = open("sy-debug.log", O_WRONLY | O_APPEND | O_CLOEXEC, 0644);
    StdDebug = MkFDWriter(fd);
}
