// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "ast/ast.h"
#include "vm/value.h"
#include "vm/vtype_ops.h"
#include "vm/vm.h"
#include "vm/command.h"

#include "asteval/eval.h"

typedef struct Scope        Scope;
typedef struct Frame        Frame;
typedef struct VarDef       VarDef;
typedef struct FuncDef      FuncDef;
typedef struct FuncCall     FuncCall;
typedef struct FuncRouter   FuncRouter;
typedef struct HeapFrameRef HeapFrameRef;
typedef struct PipeInstance PipeInstance;

TYPE_INFO_PROTO(Scope);
TYPE_INFO_PROTO(Frame);
TYPE_INFO_PROTO(VarDef);
TYPE_INFO_PROTO(FuncDef);
TYPE_INFO_PROTO(FuncCall);
TYPE_INFO_PROTO(FuncRouter);
extern const TypeInfo ScopePtrTI;

DEFINE_SLICE(Scope *,        Scopes);
DEFINE_SLICE(VarDef *,       VarDefs);
DEFINE_SLICE(FuncDef *,      FuncDefs);
DEFINE_SLICE(FuncCall *,     FuncCalls);
DEFINE_SLICE(FuncRouter,     FuncRouters);
DEFINE_SLICE(HeapFrameRef *, HeapFrameRefs);
DEFINE_SLICE(PipeInstance *, PipeInstances);

typedef enum {
    STGlobal = 0,
    STFunc   = 1,
    STPipe   = 2,
} ScopeType;

typedef struct FuncRouter {
    Str         name;
    Strs        names;
    FuncRouters childs;    
    FuncDef    *func;
} FuncRouter;

typedef struct FileScope {
    bool cookieAllocated;
    i32  cookie;
} FileScope;

typedef struct Scope {
    ScopeType  type;
    bool incremental; // true for repl, allows to redefine functions

    Str name; // for debugging purposes
    Str funcName;
    Str scriptName; // set only for scripts, not imports
                     
    FileScope *file;

    Scope    *parent;
    Frame    *frame;
    VarDefs   vars;  // all variables used in this scope
    FuncDefs  funcs; // all functions defined in this scope
    FuncCalls calls; // all functions calls in this scope

    PipeInstances pipes;
    Scopes childs;

    FuncRouter root;   // hierarchy of all function names defined in this scope
    CmdRouter  router; // hierarchy of all names in global scope
    CmdRouter  export;
} Scope;

// Frame keeps track of physical variable location in scope. Several Scopes can
// share the same frame, e.g. an if-block within a function uses function's
// Frame. It is also used for a global scope, there numHeapVars and refs.len
// should be 0.
typedef struct Frame {
    i32 numLocalVars; // vars that live on a stack frame
    i32 numHeapVars;  // vars that live in a VRefFrame in the heap

    VarDefs vars; // all vars used in this frame

    HeapFrameRefs refs; // list of referenced HeapFrames
} Frame;

typedef enum {
    VTGlobal    = 0,
    VTLocal     = 1,
    VTReference = 2,
} VarType;
TYPE_INFO_PROTO(VarType);

typedef struct HeapFrameRef {
    Frame *frame;
    i32    index; // i.e. vm->stack[index]
} HeapFrameRef;

typedef struct VarDef {
    Scope *scope;
    Str    name;

    bool isReferenced;

    VarType type;
    i32 index;
    i32 indexInHeapFrame;
    HeapFrameRef *heapFrame;

    Interface loc;

    VarDef *ref; // variable in its original scope
} VarDef;

typedef struct PipeInstance {
    Scope scope;
    Frame frame;
    NodeBinCmd *pipe;
} PipeInstance;
TYPE_INFO_PROTO(PipeInstance);

typedef struct FuncDef {
    Str  fullName;
    Strs names;
    Scope scope;
    Frame frame;

    NodeFunc *func;

    OptMapper *om;

    Cmd cmd;
} FuncDef;
TYPE_INFO_PROTO(FuncDef);

typedef struct FuncCall {
    NodeExec *exec;

    RunnerMod   modifier; // 'defer', 'wrap', 'run'
    Strs        modArgs;  // 'try', 'ignore', 'time', etc.
    NodeExprs   args;     // actual function name and args
    Strs        plainArgs; // same as args, but string
    FuncRouter *router;
} FuncCall;

void ScopePass(
    Arena *a, VM *vm, Scope *s, SourceErrors *errs, NodeStmts stmts, NodeFile *file
);


extern const Strs SyModifiers;
