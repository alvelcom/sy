// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

#include "core/defer.h"
#include "core/sync.h"
#include "core/system.h"

#if defined(__MACH__)

    static NSyncMu fdLock;

    int pipe2(int fds[2], int flags) {
        if ((flags &~ (O_CLOEXEC | O_NONBLOCK)) != 0) {
            errno = EINVAL;
            return -1;
        }

        NSyncMuLock(&fdLock);
        defer {
            int saved = errno;
            NSyncMuUnlock(&fdLock);
            errno = saved;
        }

        int ret = pipe(fds);
        if (ret) {
            return ret;
        }

        for (i32 i = 0; i < 2; i++) {
            if (flags & O_CLOEXEC) {
                ret = fcntl(fds[i], F_GETFD);
                if (ret == -1) goto err;
                ret = fcntl(fds[i], F_SETFD, ret | FD_CLOEXEC);
                if (ret == -1) goto err;
            }
            if (flags & O_NONBLOCK) {
                ret = fcntl(fds[i], F_GETFL);
                if (ret == -1) goto err;
                ret = fcntl(fds[i], F_SETFL, ret | O_NONBLOCK);
                if (ret == -1) goto err;
            }
        }

        return 0;

    err:
        int saved = errno;
        close(fds[0]);
        close(fds[1]);
        errno = saved;
        return ret;
    }

    pid_t Fork() {
        NSyncMuRLock(&fdLock);
        pid_t result = fork();
        int saved = errno;
        if (result != 0) {
            NSyncMuRUnlock(&fdLock);
        } else {
            fdLock = (NSyncMu){};
        }
        errno = saved;
        return result;
    }

#endif
