// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/io.h"
#include "core/strbuf.h"

typedef struct {
    Arena    *arena;
    bool     failed;
    Bytes    log;
    duration taken;
} testStatus;

typedef struct {
    Str file;
    Str name;
    void (*func)();

    testStatus *status;
} testSpec;

int RunTestSpecs(int argc, char *argv[argc], testSpec *specs);

extern const char *package;
extern const char *testFile;

extern DirectWriter RealStdOut;
extern DirectWriter RealStdErr;

extern testStatus *current;

