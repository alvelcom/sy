// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <stdio.h>
#include <string.h>

#include "core/defer.h"
#include "core/fmt.h"
#include "core/sync.h"
#include "core/sync_io.h"

#include "testing/runner.h"

DirectWriter RealStdOut;
DirectWriter RealStdErr;

testStatus *current;

struct config {
    bool verbose;
    Strs focus;
    i32  count;
};

struct config parseOpts(int argc, char *argv[argc]) {
    struct config out = {};
    for (int i = 1; i < argc; i++) {
        Str s = InplaceStr(argv[i]);
        if (StrEqual(s, S("-v")) || StrEqual(s, S("--verbose"))) {
            out.verbose = true;
            continue;
        }
        if (StrEqual(s, S("-c")) || StrEqual(s, S("--count"))) {
            i++;
            if (i == argc || (out.count = atoi(argv[i]) > 0)) {
                printf("%s: %s should be followed by an positive integer number\n", argv[0], argv[i-1]);
                exit(1);
            }
            continue;
        }
        if (StrHasPrefix(s, S("-"))) {
            printf("%s: unknown option %s\n", argv[0], argv[i]);
            exit(1);
        }
        APPEND(out.focus, s);
    }
    return out;
}

static void run(struct config cfg, testSpec *spec) {
    Arena *a = NewArena();
    spec->status = current = NEW(testStatus);
    *current = (testStatus) {
        .arena = a,
    };

    SyncWriter capture = { .w = MkIface(BytesWriter, &current->log) };
    if (cfg.verbose) {
        printf("-- %.*s --\n", (i32)spec->name.len, spec->name.a);
    } else {
        StdErr = StdOut = MkIface(SyncDirectWriter, &capture);
    }
    
    volatile monotonic start = NOW();
    spec->func();
    volatile monotonic end = NOW();

    StdOut = RealStdOut;
    StdErr = RealStdErr;

    if (current->failed) {
        printf("-- %.*s failed --\n", (i32)spec->name.len, spec->name.a);
        printf("%.*s\n", (int)current->log.len, current->log.a);
    }
    if (cfg.verbose) {
        printf("\n");
    }
    if (current->log.a) {
        free(current->log.a);
    }

    FreeArena(a);
    current->taken = end - start;
}

int RunTestSpecs(int argc, char *argv[argc], testSpec *specs) {
    struct config cfg = parseOpts(argc, argv);
    defer { free(cfg.focus.a); };

    ThreadControl tc = {};
    InitThreadControl(&tc);
    ThisThread = &tc;
    InstallCancelHandlers(&tc);
    defer { RemoveCancelHandlers(); FreeThreadControl(&tc); }

    RealStdOut = StdOut;
    RealStdErr = StdErr;
    monotonic start = NOW();

    i32 maxFile = 0;
    i32 maxName = 0;
    bool hasFailed = false;
    for (int i = 0; specs[i].func != 0; i++) {
        if (cfg.focus.len > 0) {
            bool skip = true;
            for (i32 j = 0; j < cfg.focus.len; j++) {
                if (StrHasPrefix(specs[i].name, cfg.focus.a[j])) {
                    skip = false;
                    break;
                }
            }
            if (skip) {
                continue;
            }
        }

        run(cfg, &specs[i]);
        maxFile = MAX(maxFile, (i32)specs[i].file.len);
        maxName = MAX(maxName, (i32)specs[i].name.len);
        hasFailed |= current->failed;
    }

    monotonic end = NOW();
    printf("-- package %s --\n", package);

    for (int i = 0; specs[i].func != 0; i++) {
        testSpec spec = specs[i];
        if (!spec.status) { 
            continue;
        }
        testStatus status = *spec.status;
        printf("%-*.*s  %-4s %7.2fms\n",
            maxName, (i32)spec.name.len, spec.name.a,
            status.failed ? "FAIL" : "OK",
            (double)status.taken / 1e6);
        free(spec.status);
    }
    printf("%-*s  %-4s %7.2fms\n",
        maxName, "TOTAL",
        hasFailed ? "FAIL" : "OK",
        (double)(end - start) / 1e6);
    return hasFailed ? 1 : 0;
}
