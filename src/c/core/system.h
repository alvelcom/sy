// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include <unistd.h>

#if defined(__MACH__)
    int pipe2(int fds[2], int flags);
    pid_t Fork();
#else
#   define Fork() fork()
#endif
