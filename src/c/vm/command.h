// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "ast/ast.h"
#include "vm/vm.h"

INTERFACE_METHODS(Cmd)
    // Run a command or function. It receives arguments over vm->argstack and,
    // if necessary, allocates its own vm->stack frame. Upon completion callee
    // is responsible to clean and remove the frame for vm->argstack and bring
    // vm->stack back in the original condition.
    Error (*Run)(void *self, VM *vm);

    // RunStack is like Run, but passes data around via vm->argstack instead of
    // using vm->in and vm->out.  To destinguish input data from arguments, the
    // third parameter tells how many input data items are supplied.
    //   before call: argstack = [in0,  in1,  in2,  arg1, arg0], inLen = 3
    //   after  call: argstack = [out0, out1, out2, out3]
    Error (*RunStack)(void *self, VM *vm, i32 inLen);

    // At least one of Run and RunStack should be implemented. RunStack is
    // considered to be more efficient, as it avoids allocation of new vm->in
    // and vm->out is some cases.
    //
    // When both Run and RunStack are implemented, the runtime will pick
    // whatever it thinks the better in a given situation.

    const DocTab *Doc;          // (optional) print help
    Str (*Summary)(void *self); // (optional)
END_INTERFACE
TYPE_INFO_PROTO(Cmd);
DEFINE_TUPLE2(Cmd, Error);

INTERFACE_METHODS(FmtCmd)
    Error (*From)(void *self, VM *vm, i32 inLen);
    Error (*To)(void *self, VM *vm, i32 inLen);
END_INTERFACE
IMPLEMENT_PROTO(FmtCmd, StoredFmtCmd, Stored);
IMPLEMENT_PROTO(FmtCmd, StoredRevFmtCmd, Stored);

Error VCall(VM *vm, Value func);
Value VCall1(VM *vm, Value func, Value CONSUME arg);

Value MkWrapCmd(VM *vm, Value cmd, Value location);
Value MkClosure(
    Zone *z, CONSUME Value cmd, VMFrameInfo fi, CONSUME MemValues stack
);

/*
 * Cmd Router
 */
typedef struct {
    Str  name;
    Cmd  cmd;
    bool skip; // don't show in help
} CmdName;
DEFINE_SLICE(CmdName, CmdNames);

typedef struct CmdRouter {
    Str name, summary;
    Doc prologue, epilogue;

    void *parent; // must be unique for each scope/parent, NULL for static.
                  // used in astpass
    bool imported;
    bool builtin;
    bool dontPrefix;

    CmdNames cmds;
    u32s     hashes;
    Cmd      default_;
} CmdRouter;
TYPE_INFO_PROTO(CmdRouter);
IMPLEMENT_PROTO(Doc, CmdRouterDoc, CmdRouter);
IMPLEMENT_PROTO(Cmd, CmdRouterCmd, CmdRouter);

CmdRouter *CmdRouterCopy(Arena *a, CmdRouter *router);
CmdName *CmdRouterFindNoRec(CmdRouter *router, u32 hash, Str name);
CmdName *CmdRouterFind(CmdRouter *router, Str name);
Cmd CmdRouterTrueFallback(CmdRouter *router);
void CmdRouterAdd(Arena *a, CmdRouter *router, Str name, Cmd cmd);
void CmdRouterRehash(CmdRouter *router);
void CmdRouterRehashRecursively(CmdRouter *router);

#define MK_CMD_ROUTER(name_, descr, array, def) {   \
    .name = S(name_),                               \
    .summary = S(descr),                            \
    .builtin = true,                                \
    .cmds = {                                       \
        (CmdName *)array,                           \
        ARRAY_LEN(array),                           \
    },                                              \
    .hashes = ((u32s){                              \
        (u32[ ARRAY_LEN(array) ]){},                \
        ARRAY_LEN(array)                            \
    }),                                             \
    .default_ = def,                                \
}

/*
 * OptMapper
 */
typedef struct ArgDst {
    Interface varLoc;

    Str    name; // argument name for error messages
    Str    fmt;
    Str    summary;
    FmtCmd fmtCmd;
} ArgDst;
DEFINE_SLICE(ArgDst, ArgDsts);

typedef struct OptKV {
    Str name;
    ArgDst dst;

    bool isBool;
    bool append;
} OptKV;
DEFINE_SLICE(OptKV, OptKVs);

typedef struct OptMapperChain OptMapperChain;
struct OptMapperChain {
    ArgDsts fake;
    ArgDsts head;
    ArgDsts optional;
    ArgDst *elipsis;

    Cmd             cmd;
    OptMapperChain *onMoreArguments;
};

typedef struct ALIGN16 {
    Str name, summary;
    Doc synopsis, description, options;

    VMFrameInfo frame;
    bool        leaveElipsis; // keep elipsis arguments on argstack

    OptKVs shortOpts;
    OptKVs longOpts;

    OptMapperChain chain;
} OptMapper;

TYPE_INFO_PROTO(OptMapper);

IMPLEMENT_PROTO(Doc, OptMapperDoc,       OptMapper);
IMPLEMENT_PROTO(Cmd, OptMapperCmd,       OptMapper);
IMPLEMENT_PROTO(Cmd, OptMapperCmd_Stack, OptMapper);
IMPLEMENT_PROTO(Cmd, OptMapperCmd_Both,  OptMapper);
IMPLEMENT_PROTO(Cmd, OptMapperClosureCmd,OptMapper);

static always_inline OptMapper *CmdCastToOptMapper(Cmd cmd) {
    OptMapper *om = CAST(cmd, OptMapperCmd);
    if (!om)   om = CAST(cmd, OptMapperCmd_Stack);
    if (!om)   om = CAST(cmd, OptMapperCmd_Both);
    if (!om)   om = CAST(cmd, OptMapperClosureCmd);
    return om;
}

/*
 * FrameMapper
 */
typedef struct {
    VMFrameInfo frame; // 1. create a new vm->stack frame
    i32s        map;   // 2. initialize vm->stack[i] from parentFrame[map[i]]
    Cmd         cmd;   // 3. run this cmd
} FrameMapper;
TYPE_INFO_PROTO(FrameMapper);
IMPLEMENT_PROTO(Cmd, FrameMapperCmd, FrameMapper);

/*
 * TopStackCmd takes LAST(vm->argstack) and runs it
 */
IMPLEMENT_PROTO(Cmd, TopStackCmd, Empty);

/*
 * LeaveCmd runs VMLeave after running a command
 */
IMPLEMENT_PROTO(Cmd, LeaveCmd, Cmd);

extern Cmd CmdCD;

/*
 * Testing stub
 */
typedef struct {
    i32 calls;
    bool printArgs;
} CmdTest;
IMPLEMENT_PROTO(Cmd, CmdTestCmd, CmdTest);
TYPE_INFO_PROTO(CmdTest);
