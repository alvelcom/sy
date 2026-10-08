// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <fcntl.h>
#include <sys/param.h>
#include <unistd.h>

#include "core/ansiterm.h"
#include "core/buffered_io.h"

static char stdInBuffer[4096];

Reader StdIn = MkIface(BufferedReader, &(struct BufferedReader){
    .r = { &FDDirectReader, (void *)(intptr_t)0 },
    .originalBuf.a   = stdInBuffer,
    .originalBuf.cap = sizeof(stdInBuffer),
});

DirectWriter StdOut = { &FDDirectWriter, (void *)(intptr_t)1 };
DirectWriter StdErr = { &FDDirectForceWriter, (void *)(intptr_t)2 };

DirectWriter StdDebug = { &FDDirectWriter, (void *)(intptr_t)-1 };

ANSITerm StdTerm;

static void init() __attribute__((constructor));
static void init() {
    fcntl(0, F_SETFL, O_NONBLOCK);
    fcntl(1, F_SETFL, O_NONBLOCK);
    fcntl(2, F_SETFL, O_NONBLOCK);

    if (isatty(0)) {
        StdTerm.in = MkFDReader(0);
        CAST(StdIn, BufferedReader)->r = MkIface(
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

    int fd = open("dbg", O_WRONLY | O_APPEND | O_CLOEXEC | O_NONBLOCK, 0644);
    StdDebug = MkFDWriter(fd);
}
