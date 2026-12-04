// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <pthread.h>
#include <signal.h>

#include "core/defer.h"
#include "core/reflection.h"

#include "builtin/builtin.h"

#include "cmd/sy/engine.h"
#include "cmd/sy/sy.h"

static Str2s makeEnviron(Arena *a, char *envp[]) {
    i32 envs = 0;
    while (envp[envs] != NULL) {
        envs++;
    }
    if (envs == 0) {
        return (Str2s){};
    }

    Str2s environ = ARENA_MAKE_SLICE(a, Str2s, 0, envs);
    for (i32 i = 0; i < envs; i++) {
        Str line = StrCCopy(a, envp[i]);
        isize idx = StrIndexByte(line, '=');
        if (idx <= 0) {
            continue;
        }
        Str2 env = { SUBSLICE(line, 0, idx), SUBSLICE(line, idx+1, line.len) };
        APPEND_LOCAL(environ, env);                
    }
    return environ;
}

static Strs makeArgs(Arena *a, int argc, char *argv[]) {
    Strs args = ARENA_MAKE_SLICE(a, Strs, argc, argc);
    for (i32 i = 0; i < argc; i++) {
        IDX(args, i) = StrCCopy(a, argv[i]);
    }
    return args;
}

int main(int argc, char *argv[], char *envp[]) {
    ThreadControl tc;
    InitThreadControl(&tc);
    tc.tid = pthread_self();
    ThisThread = &tc;
    defer { ThisThread = NULL; FreeThreadControl(&tc); }

    sigaction(SIGPIPE, &(struct sigaction){ .sa_handler = SIG_IGN }, NULL);

    Arena a = {};
    defer { FreeArena(&a); }

    Str2s environ = makeEnviron(&a, envp);
    Strs args = {};
    if (argc > 1) {
        args = makeArgs(&a, argc-1, &argv[1]);
    }

    BuiltinsInit();

    Runtime runtime;
    InitRuntime(&runtime, environ);
    defer { FreeRuntime(&runtime); }

    Value cwd = MkCWD(runtime.vm.zone);
    Error err = AS(cwd, Error);
    if (err.tab) {
        EPrintf("sy: %w\n", err);
        return -1;
    }
    MSet(&runtime.vm.cwd, cwd);

    Cmd sy = NewSy(&a, &runtime);
    err = RuntimeRunCmd(&runtime, sy, args);
    if (err.tab) {
        DECL_BUF_WRITER(bufErr, StdErr, 512);
        LoaderFormatError(&runtime.loader, err, bufErr);
        FREE(err);
        return 2;
    }
    return 0;
}
