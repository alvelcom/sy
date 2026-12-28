// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/freer.h"
#include "core/defer.h"
#include "core/sync.h"

#include "vm/alloc.h"
#include "vm/stream.h"

typedef struct {
    MemValue mem;
    NSyncMu  mu;
} MuMemValue;
DEFINE_SLICE(MuMemValue, MuMemValues);
DEFINE_SLICE(MemValue *, MemValuePtrs);

typedef struct {
    MemValue *mem;
    NSyncMu  *mu;
} VarRef;
DEFINE_SLICE(VarRef, VarRefs);

typedef struct {
    i32 stackSize;
    i32 heapSize;
} VMFrameInfo;
TYPE_INFO_PROTO(VMFrameInfo);

INTERFACE_PROTO(Cmd);
INTERFACE_PROTO(FmtCmd);

typedef struct {
    MuMemValues vars;
    Arena *codeArena;
    Cmd    system;
    i32    cookies;
} Global;

typedef struct {
    duration userCPU;
    duration systemCPU;
    isize    extExecs;   
} VMStat;

// VM keeps the state for a single thread of sysh execution
typedef struct ALIGN_CACHE_LINE VM {
    MemValues stack;
    ExValues  argstack;

    Zone   *zone;
    Global *global;

    MemValue cwd;
    MemValue env;
    MemValue cookies;
    Value fakePC;

    Source in;
    Sink   out;
    Sink   err;

    i32 *jobToken;

    VMStat stat;
    bool   inEnabled;
    bool   background;
} VM;

void InitVM(VM *vm, Global *global);
void VMNewThread(VM *child, VM *parent);
void FreeVM(VM *vm);

void VMStatAdd(VMStat *to, VMStat from);

#define VMTRACE(vm, name)                               \
    FPrintf(                                            \
        StdErr,                                         \
        "%s(\n\tstack=%p:%d@%v,\n\targs =%p:%d@%v)\n",  \
        S(name),                                        \
        vm->stack.a, vm->stack.len,                     \
        MkIface(MemValuesTI, &vm->stack),               \
        vm->argstack.a, vm->argstack.len,               \
        MkIface(MemValuesTI, &vm->argstack)             \
    );                                                  \
    defer {                                             \
        FPrintf(                                        \
            StdErr,                                     \
            "/ %s(\n\tstack=%p:%d@%v,\n\targs =%p:%d@%v)\n", \
            S(name),                                    \
            vm->stack.a, vm->stack.len,                 \
            MkIface(MemValuesTI, &vm->stack),           \
            vm->argstack.a, vm->argstack.len,           \
            MkIface(MemValuesTI, &vm->argstack)         \
        );                                              \
    }

// VMNewFrame save the current vm->stack, allocates a new stack frame of a given
// size, and returns it. It doesn't change vm->stack, which might be useful for
// a caller to set callee local variables.
static inline MemValues VMNewFrame(VM *vm, i32 size) {
    if (unlikely(vm->stack.len + 2 + size > vm->stack.cap)) {
        Panicf("stack overflow (stack growth is not yet implemented)");
    }

    Value save = { .tag = VTPlain, .type = VSavedFrame };
    save.data32[1] = vm->stack.len;
    save.data32[2] = size; // anything above is defer
    save.data32[3] = 0; // not used

    APPEND(vm->stack, (MemValue){ vm->fakePC });
    vm->fakePC = (Value){};
    APPEND(vm->stack, (MemValue){ save });
    MemValues out = {
        .a   = vm->stack.a   + vm->stack.len,
        .cap = vm->stack.cap - vm->stack.len,
        .len = size,
    };
    memset(out.a, 0, ValueSize*size);
    return out;
}

// VMEnter saves the vm->stack and creates a new frame of a given size. Used by
// callee.
static inline void VMEnter(VM *vm, i32 size) {
    vm->stack = VMNewFrame(vm, size);
}

static inline void VMEnterFrame(VM *vm, VMFrameInfo frame) {
    vm->stack = VMNewFrame(vm, frame.stackSize);
    if (frame.heapSize) {
        vm->stack.a[0].v = MkHeapFrame(vm->zone, frame.heapSize);
    }
}

// VMDefer remembers a function that will be called on VMLeave
static inline void VMDefer(VM *vm, CONSUME Value func) {
    if (unlikely(vm->stack.len == vm->stack.cap)) {
        Panicf("too many defers, but stack growth is not yet implemented");
    }
    APPEND_LOCAL(vm->stack, (MemValue){func});
}

Error VMRunDefers(VM *vm, Error passthrough);

// VMLeave calls all saved defers for this frame and restores vm->stack. Used
// by callee.
#define VMLeave(vm) VMLeave_(vm, CODE_LOCATION)
static inline void VMLeave_(VM *vm, const CodeLocation *cl) {
    Value save = (vm->stack.a - 1)->v;
    assert(save.type == VSavedFrame);

    i32 size = save.data32[2];
    if (vm->stack.len > size) {
        Panicf("VMLeave should not be used with defers");
    }

    MCleanAll_(vm->stack, cl);
    vm->fakePC = (Value){};

    i32 len = save.data32[1];
    vm->stack = (MemValues){
        .a   = vm->stack.a   - len - 2,
        .cap = vm->stack.cap + len + 2,
        .len = len,
    };
}

#define VMLeaveDefers(vm, err) VMLeaveDefers_(vm, err, CODE_LOCATION)
static inline Error VMLeaveDefers_(VM *vm, Error err, const CodeLocation *cl) {
    Value save = (vm->stack.a - 1)->v;
    assert(save.type == VSavedFrame);

    i32 size = save.data32[2];
    if (vm->stack.len > size) {
        err = VMRunDefers(vm, err);
    }

    MCleanAll_(vm->stack, cl);
    vm->fakePC = (Value){};

    i32 len = save.data32[1];
    vm->stack = (MemValues){
        .a   = vm->stack.a   - len - 2,
        .cap = vm->stack.cap + len + 2,
        .len = len,
    };
    return err;
}

static inline void VMArgsSave(VM *vm, i32 reserve) {
    if (unlikely(vm->argstack.len + 1 + reserve  > vm->argstack.cap)) {
        Panicf("stack overflow (argument stack growth is not yet implemented)");
    }

    Value save = { .tag = VTPlain, .type = VSavedFrame };
    save.data32[1] = vm->argstack.len;
    save.data32[2] = 0; // not used
    save.data32[3] = 0; // not used

    APPEND(vm->argstack, (MemValue){save});
    vm->argstack = (ExValues){
        .a   = vm->argstack.a   + vm->argstack.len,
        .cap = vm->argstack.cap - vm->argstack.len,
        .len = reserve,
    };
    memset(vm->argstack.a, 0, ValueSize*reserve);
}

static inline void VMArgsRestore(VM *vm) {
    Value save = (vm->argstack.a - 1)->v;
    assert(likely(save.type == VSavedFrame));

    MCleanAll(E2Ms(vm->argstack));

    i32 len = save.data32[1];
    vm->argstack = (ExValues){
        .a   = vm->argstack.a   - len - 1,
        .cap = vm->argstack.cap + len + 1,
        .len = len,
    };
}

static inline void VMArgsPush(VM *vm, CONSUME Value v) {
    APPEND_LOCAL(vm->argstack, (MemValue){v});
}

static inline Value VMArgsPop(VM *vm, i32 inLen) {
    if (inLen == vm->argstack.len) {
        return (Value){ .type = VEnd };
    } else if (inLen == 0) {
        return ExIterRPop(&vm->argstack);
    } else {
        ExValues args = SHIFT(vm->argstack, inLen);
        Value result = ExIterRPop(&args);
        vm->argstack.len = inLen + args.len;
        return result;
    }
}

static inline Value VMArgsPeek(VM *vm, i32 inLen) {
    return ExIterRPeek(SHIFT(vm->argstack, inLen));
}

static inline MemValues VMArgsReserve(VM *vm, i32 len) {
    assert(vm->argstack.len + len <= vm->argstack.cap);
    MemValues out = {
        &vm->argstack.a[vm->argstack.len], len, len
    };
    vm->argstack.len += len;
    return out;
}

static inline void VMArgsResize(VM *vm, i32 len) {
    assert(len <= vm->argstack.cap);
    for (i32 i = vm->argstack.len - 1; i >= len; i--) {
        MClean(&vm->argstack.a[i]);
    }
    vm->argstack.len = len;
}

IMPLEMENT_PROTO(TI, GlobalVarLocTI, void);
IMPLEMENT_PROTO(TI, LocalVarLocTI,  void);
IMPLEMENT_PROTO(TI, HeapVarLocTI,   void);
IMPLEMENT_PROTO(TI, EnvVarLocTI,    void);
IMPLEMENT_PROTO(TI, CookieVarLocTI, void);

void GlobalGrowVars(Global *global, i32 target);

#define MkGlobalVarLoc(idx)    (Interface){ .tab = (void *)&GlobalVarLocTI, .data = (uintptr_t)(idx) }
#define MkLocalVarLoc(idx)     (Interface){ .tab = (void *)&LocalVarLocTI,  .data = (uintptr_t)(idx) }
#define MkHeapVarLoc(idx, sub) (Interface){ .tab = (void *)&HeapVarLocTI,  .data = ((uintptr_t)(idx) | (uintptr_t)(sub)<<32) }
#define MkEnvVarLoc()          (Interface){ .tab = (void *)&EnvVarLocTI }
#define MkCookieVarLoc(idx)    (Interface){ .tab = (void *)&CookieVarLocTI, .data = (uintptr_t)(idx) }


static inline VarRef FollowVarLoc(VM *vm, Interface var) {
    const TypeInfo *tab = (void *)var.tab;

    if (tab == &GlobalVarLocTI) {
        i32 index = (intptr_t)var.self;
        MuMemValue *muMem = &IDX(vm->global->vars, index);
        return (VarRef){ &muMem->mem, &muMem->mu };
    }
    if (tab == &LocalVarLocTI) {
        i32 index = (intptr_t)var.self;
        return (VarRef){ &IDX(vm->stack, index), NULL };
    }
    if (tab == &HeapVarLocTI) {
        i32 index = (uintptr_t)var.self & ((1l << 32) - 1);
        i32 sub   = (uintptr_t)var.self >> 32;
        Value heap = IDX(vm->stack, index).v;
        Stored *s = VStored(heap);
        if (unlikely(!s)) {
            Panicf("%v: Local(%d) is NULL", var, index);
        }
        return (VarRef){
            (void *)&s->a[sub],
            (void *)&s->a[sub + heap.ref.data],
        };
    }
    if (tab == &EnvVarLocTI) {
        return (VarRef){ &vm->env, NULL };
    }
    if (tab == &CookieVarLocTI) {
        i32 index = (intptr_t)var.self;
        isize len = VLen(vm->cookies.v);
        if (unlikely(index >= len)) {
            VListGrow(vm->zone, &vm->cookies, index + 1);
        }
        Error err = {};
        defer { assert(err.tab == NULL); }
        return (VarRef){
            VIndexUpdate(vm->zone, &vm->cookies, MkInt(index), &err) 
        };
    }

    Panicf("bad var location: %v", var);
}

static inline VarRef FollowLocalVarLoc(MemValues vars, TI var) {
    const TypeInfo *tab = var.tab;

    if (tab == &LocalVarLocTI) {
        i32 index = (intptr_t)var.self;
        return (VarRef){ &IDX(vars, index), NULL };
    }
    if (tab == &HeapVarLocTI) {
        i32 index = (uintptr_t)var.self & ((1l << 32) - 1);
        i32 sub   = (uintptr_t)var.self >> 32;
        Value heap = IDX(vars, index).v;
        Stored *s = VStored(heap);
        return (VarRef){
            (void *)&s->a[sub],
            (void *)&s->a[sub + heap.ref.data],
        };
    }

    Panicf("bad var location: %v", var);
}

void  VMStackTrace(VM *vm, Values *stack);
Value VMCallerLocation(VM *vm);

IMPLEMENT_PROTO(Error, VMBreakError,    void);
IMPLEMENT_PROTO(Error, VMContinueError, void);
IMPLEMENT_PROTO(Error, VMReturnError,   void);

#define MkBreak(n)    (Error){ &VMBreakError,    (void *)(intptr_t)(n) }
#define MkContinue(n) (Error){ &VMContinueError, (void *)(intptr_t)(n) }
#define MkReturn      (Error){ &VMReturnError }
