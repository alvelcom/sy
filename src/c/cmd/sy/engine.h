// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/arena.h"

#include "asteval/pass.h"
#include "formatter/txtar.h"
#include "parser/parser.h"
#include "unilex/lexer.h"
#include "asteval/eval.h"

typedef struct SourceFile SourceFile, *SourceFilePtr;
DEFINE_SLICE(SourceFile *, SourceFiles);
DEFINE_TUPLE2(SourceFilePtr, Error);

typedef enum {
    SFNew,
    SFParsed,
    SFScoped,
    SFReady,
    SFUnloaded,
    SFError,
} SourceFileState;

typedef struct SourceFile {
    Arena *arena;

    SourceFileState state;
    SourceRange     srcRange;

    Str name;
    ZStr path;
    Str scriptName; // argv[0] for a script

    Str       src;
    Lexems    lexems;
    NodeFile *file; // NULL for repl
    NodeStmts stmts;
    Strs      imports;
    Scope    *scope;
} SourceFile;

typedef struct {
    VM *vm;

    Frame global;

    SourceFiles files;
    SourceFiles ready;
    SourcePos   lastSourcePos;
} Loader;

void UnloadAll(Loader *l);

typedef struct {
    Global global;

    Arena  arena;
    Scope  scope;
    Loader loader;
    VM     vm;
} Runtime;
TYPE_INFO_PROTO(Runtime);

void InitRuntime(Runtime *r, Str2s environ);
void FreeRuntime(Runtime *r);

Error RuntimePreload(Runtime *r, Str filename, SourceErrors *errs);
Error RuntimeEval(Runtime *r, Str in, SourceErrors *errs);
Error RuntimeRunCmd(Runtime *r, Cmd cmd, Strs args);

T2(Cmd, Error) RuntimeLoadScript(Runtime *r, Str file, SourceErrors *errs);
T2(Cmd, Error) RuntimeLoadTest(Runtime *r, Str file, SourceErrors *errs);

SourceFile *LoaderGetBySourcePos(Loader *ld, SourcePos pos);
void LoaderFormatError(Loader *l, Error err, Writer w);
