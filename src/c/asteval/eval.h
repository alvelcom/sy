// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "ast/ast.h"
#include "vm/vm.h"
#include "vm/command.h"

typedef struct {
    // positions of NodeIndex, NodeSlice, NodePath, so that they can be
    // precomputed before taking variable lock
    i32s preEvaluate;
} SelCache;
TYPE_INFO_PROTO(SelCache);

typedef enum RunnerMod {
    RMRun,
    RMDefer,
    RMWrap,
} RunnerMod;
TYPE_INFO_PROTO(RunnerMod);

typedef struct {
    RunnerMod modifier;
    i32       elipsis; // count of elipsis

    NodeExprs exprs; // 1. eval exprs and put results onto argstack
    Cmd cmd;         // 2. (depending on the modifier) run, wrap or defer this cmd

    Value location; // call site location
} CmdRunner;
TYPE_INFO_PROTO(CmdRunner);

typedef struct {
    RunnerMod modifier;
    i32 elipsis; // exprs.len + elipsis is vm->argstack allocation size

    NodeExprs exprs;   // 1. eval exprs and put results onto argstack
    VMFrameInfo frame; // 2. allocate new vm->stack
    i32s      map;     // 3. initialize vm->stack[i] from parent[map[i]], unless it's -1
    Cmd       cmd;     // 4. (depending on the modifier) run, wrap or defer this cmd

    Value location; // call site location
} ClosRunner;
TYPE_INFO_PROTO(ClosRunner);

typedef struct {
    Cmd cmd;
    Value location; // call site location
} CoProcMod;
typedef struct { Cmd cmd; } HelpMod;
typedef struct { Cmd cmd; } HoldMod;
typedef struct { Cmd cmd; } HoldErrMod;
typedef struct { Cmd cmd; } IgnoreMod;
typedef struct { Cmd cmd; } MergeMod;
typedef struct { Cmd cmd; } MuteMod;
typedef struct { Cmd cmd; } NoErrMod;
typedef struct { Cmd cmd; } NoOutMod;
typedef struct { Cmd cmd; } TimeMod;
typedef struct { Cmd cmd; } ToErrMod;
typedef struct { Cmd cmd; } TryMod;
typedef struct { Cmd cmd; } OKMod;
typedef struct { Cmd cmd; } FailsMod;
TYPE_INFO_PROTO(CoProcMod);
TYPE_INFO_PROTO(HelpMod);
TYPE_INFO_PROTO(HoldMod);
TYPE_INFO_PROTO(HoldErrMod);
TYPE_INFO_PROTO(IgnoreMod);
TYPE_INFO_PROTO(MuteMod);
TYPE_INFO_PROTO(NoErrMod);
TYPE_INFO_PROTO(NoOutMod);
TYPE_INFO_PROTO(MergeMod);
TYPE_INFO_PROTO(TimeMod);
TYPE_INFO_PROTO(ToErrMod);
TYPE_INFO_PROTO(TryMod);
TYPE_INFO_PROTO(OKMod);
TYPE_INFO_PROTO(FailsMod);
IMPLEMENT_PROTO(Cmd, CoProcModCmd, CoProcMod);
IMPLEMENT_PROTO(Cmd, HelpModCmd, HelpMod);
IMPLEMENT_PROTO(Cmd, HoldModCmd, HoldMod);
IMPLEMENT_PROTO(Cmd, HoldErrModCmd, HoldErrMod);
IMPLEMENT_PROTO(Cmd, IgnoreModCmd, IgnoreMod);
IMPLEMENT_PROTO(Cmd, MergeModCmd, MergeMod);
IMPLEMENT_PROTO(Cmd, MuteModCmd, MuteMod);
IMPLEMENT_PROTO(Cmd, NoErrModCmd, NoErrMod);
IMPLEMENT_PROTO(Cmd, NoOutModCmd, NoOutMod);
IMPLEMENT_PROTO(Cmd, TimeModCmd, TimeMod);
IMPLEMENT_PROTO(Cmd, ToErrModCmd, ToErrMod);
IMPLEMENT_PROTO(Cmd, TryModCmd, TryMod);
IMPLEMENT_PROTO(Cmd, OKModCmd, OKMod);
IMPLEMENT_PROTO(Cmd, FailsModCmd, FailsMod);

typedef struct {
    i32s copyStack; // 1. allocate stack and copy this heap frames
    NodeCmd body;   // 2. run body

    bool useOSPipe;
} PipeRunner;
TYPE_INFO_PROTO(PipeRunner);

IMPLEMENT_PROTO(Cmd, NodeCmdCmd, NodeCmd);

typedef struct {
    u32s left;
    u32s right;
} AssignExpands;
TYPE_INFO_PROTO(AssignExpands);

Error EvalStmt(VM *vm, NodeStmt node);
Error EvalCmd( VM *vm, NodeCmd node);
Error EvalExpr(VM *vm, MemValue *out, NodeExpr node);

