// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "asteval/pass.h"
#include "parser/parser.h"

#include "bestline.h"
#include "pathlookup.h"

INTERFACE(CmdCompleter)
    T2(Completions, Freer) (*Complete)(void *self, Strs cmd);
END_INTERFACE

struct TreeCompleter {
    CmdCompleter cmdCompleter;
    CmdCompleter fileCompleter;
    VarDefs   *vars;
};
IMPLEMENT_PROTO(Completer, TreeCompleter, struct TreeCompleter);

struct PathCompleter {
    PathCache   *pathCache;
    CmdCompleter fallback;
};

typedef struct CmdRouter CmdRouter;
struct ScopeCompleter {
    CmdRouter   *scope;
    CmdCompleter fallback;
};

struct CarapaceCompleter {
    ZStr cwd;
    CmdCompleter fallback;
};

struct FileCompleter {
    Value cwd;
    CmdCompleter fallback;
};

IMPLEMENT_PROTO(CmdCompleter, PathCompleter,     struct PathCompleter);
IMPLEMENT_PROTO(CmdCompleter, ScopeCompleter,    struct ScopeCompleter);
IMPLEMENT_PROTO(CmdCompleter, CarapaceCompleter, struct CarapaceCompleter);
IMPLEMENT_PROTO(CmdCompleter, FileCompleter,     struct FileCompleter);
