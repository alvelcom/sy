// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "ast/ast.h"
#include "vm/vm.h"
#include "vm/command.h"

typedef struct {
    i32s indexes; // positions of NodeIndex
    i32s colons;  // positions of NodeColon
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

typedef struct { Cmd cmd; } HelpMod;
typedef struct { Cmd cmd; } IgnoreMod;
typedef struct { Cmd cmd; } MergeMod;
typedef struct { Cmd cmd; } MuteMod;
typedef struct { Cmd cmd; } TimeMod;
typedef struct { Cmd cmd; } TryMod;
TYPE_INFO_PROTO(HelpMod);
TYPE_INFO_PROTO(IgnoreMod);
TYPE_INFO_PROTO(MuteMod);
TYPE_INFO_PROTO(MergeMod);
TYPE_INFO_PROTO(TimeMod);
TYPE_INFO_PROTO(TryMod);
IMPLEMENT_PROTO(Cmd, HelpModCmd, HelpMod);
IMPLEMENT_PROTO(Cmd, IgnoreModCmd, IgnoreMod);
IMPLEMENT_PROTO(Cmd, MergeModCmd, MergeMod);
IMPLEMENT_PROTO(Cmd, MuteModCmd, MuteMod);
IMPLEMENT_PROTO(Cmd, TimeModCmd, TimeMod);
IMPLEMENT_PROTO(Cmd, TryModCmd, TryMod);

typedef struct {
    i32s copyStack; // 1. allocate stack and copy this heap frames
    NodeCmd body;   // 2. run body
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

