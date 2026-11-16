// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <fcntl.h>
#include <unistd.h>

#include "core/defer.h"
#include "core/sync.h"
#include "core/system.h"

#if defined(__MACH__)

    static NSyncMu fdLock;

    int pipe2(int fds[2], int flags) {
        assert((flags &~ (O_CLOEXEC | O_NONBLOCK)) == 0);

        NSyncMuLock(&fdLock);
        defer { NSyncMuUnlock(&fdLock); }

        int ret = pipe(fds);
        if (ret) {
            return ret;
        }

        if (flags & O_CLOEXEC) {
            ret = fcntl(fds[0], F_SETFD, FD_CLOEXEC);
            if (ret == -1) goto err;
            ret = fcntl(fds[1], F_SETFD, FD_CLOEXEC);
            if (ret == -1) goto err;
        }
        if (flags & O_NONBLOCK) {
            ret = fcntl(fds[0], F_SETFL, O_NONBLOCK);
            if (ret == -1) goto err;
            ret = fcntl(fds[1], F_SETFL, O_NONBLOCK);
            if (ret == -1) goto err;
        }

        return 0;

    err:
        close(fds[0]);
        close(fds[1]);
        return ret;
    }

    pid_t Fork() {
        NSyncMuRLock(&fdLock);
        defer { NSyncMuRUnlock(&fdLock); }

        return fork();
    }

#endif
