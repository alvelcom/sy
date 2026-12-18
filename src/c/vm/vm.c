// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "vm/vm.h"

#include "core/reflection.h"

#include "vm/command.h"

static Error globalFormat(void *self, struct Format fmt, Writer w) {
    return FPrintf(w, "Global(%d)", (i32)(intptr_t)self);
}

static Error localFormat(void *self, struct Format fmt, Writer w) {
    return FPrintf(w, "Local(%d)", (i32)(intptr_t)self);
}

static Error heapFormat(void *self, struct Format fmt, Writer w) {
    return FPrintf(
        w, "Heap(%d:%d)",
        (i32)((uintptr_t)self & ((1ll << 32) - 1)),
        (i32)((uintptr_t)self >> 32)
    );
}

static Error cookieFormat(void *self, struct Format fmt, Writer w) {
    return FPrintf(w, "Cookie(%d)", (i32)(intptr_t)self);
}

TYPE_INFO_ZERO(GlobalVarLoc, .Format=globalFormat);
TYPE_INFO_ZERO(LocalVarLoc,  .Format=localFormat);
TYPE_INFO_ZERO(HeapVarLoc,   .Format=heapFormat);
TYPE_INFO_ZERO(CookieVarLoc, .Format=cookieFormat);
TYPE_INFO_ZERO(EnvVarLoc);

TYPE_INFO_FIELDS(VMFrameInfo)
    TIFIELD(VMFrameInfo, stackSize, &i32TI),
    TIFIELD(VMFrameInfo, heapSize,  &i32TI),
END_TYPE_INFO_FIELDS

void InitVM(VM *vm, Global *global) {
    const isize stackSize = 2*1024*1024;
    const isize outSinkBuf = 32 * 1024;
    const isize errSinkBuf = 1024;
    *vm = (VM){
        .stack  = (MemValues){
            aligned_alloc(PAGE_SIZE, stackSize), 0, stackSize / ValueSize
        },
        .argstack = (ExValues){
            aligned_alloc(PAGE_SIZE, stackSize), 0, stackSize / ValueSize
        },

        .global = global,

        .cwd.v = MkRootDir(NULL),
        .env.v = MkEmptyMap,
        .cookies.v = MkEmptyList,

        .in  = (Source){
            .imp = MkIface(EmptySrcImp, (Empty *)NULL),
        },
        .out = (Sink){
            .pending = { aligned_alloc(PAGE_SIZE, outSinkBuf), 0, outSinkBuf },
            .imp = MkIface(EmptySinkImp, (Empty *)NULL),
        },
        .err = (Sink){
            .pending = { aligned_alloc(64, errSinkBuf), 0, errSinkBuf },
            .imp = MkIface(EmptySinkImp, (Empty *)NULL),
        },

        .inEnabled = false,
    };
    vm->stack.a[0] = (MemValue){};
    vm->stack.a += 1;
    vm->stack.cap -= 1;
}

void VMNewThread(VM *child, VM *parent) {
    InitVM(child, parent->global);
    VRelease(child->cwd.v);
    child->cwd.v = VReference(parent->cwd.v);
    child->env.v = VReference(parent->env.v);
    child->cookies.v = VReference(parent->cookies.v);
    child->jobToken = parent->jobToken;
}

void FreeVM(VM *vm) {
    MClean(&vm->cwd);
    MClean(&vm->env);
    MClean(&vm->cookies);

    ARCFree(vm->in.arc);
    ARCFree(vm->out.arc);
    ARCFree(vm->err.arc);

    MCleanAll(vm->stack);
    MCleanAll(E2Ms(vm->argstack));

    vm->stack.a -= 1;
    free(vm->in.buf.a);
    free(vm->out.pending.a);
    free(vm->err.pending.a);
    free(vm->stack.a);
    free(vm->argstack.a);
}

void VMStatAdd(VMStat *to, VMStat from) {
    to->userCPU   += from.userCPU;
    to->systemCPU += from.systemCPU;
    to->extExecs  += from.extExecs;
}

Error VMRunDefers(VM *vm, Error passthrough) {
    Value save = (vm->stack.a - 1)->v;
    assert(likely(save.type == VSavedFrame));

    PUSH(bool, ThisThread->inDefer) = true;
    PUSH(bool, vm->inEnabled) = false;

    i32 size = save.data32[2];
    for (; vm->stack.len > size; ) {
        Value func = LAST(vm->stack).v;
        vm->stack.len--;

        VMArgsSave(vm, 0);
        Error err = VCall(vm, func);
        VRelease(func);
        if (err.tab) {
            passthrough = ErrJoin(passthrough, err);
        }
    }
    return passthrough;
}

void GlobalGrowVars(Global *global, i32 target) {
    while (global->vars.len < target) {
        APPEND(global->vars, (MuMemValue){});
    }
}

void VMStackTrace(VM *vm, Values *trace) {
    APPEND_LOCAL(*trace, vm->fakePC);

    MemValues frame = vm->stack;
    while (trace->len < trace->cap) {
        Value save = frame.a[-1].v;
        if (VType(save) != VSavedFrame) {
            break;
        }
        Value loc = frame.a[-2].v;
        if (VType(loc) != VBuiltinLocation || loc.staticPtr.ptr != NULL) {
            APPEND_LOCAL(*trace, loc);
        }

        i32 len = save.data32[1];
        frame = (MemValues){
            .a = frame.a - len - 2,
            .cap = frame.cap + len + 2,
            .len = len,
        };
    }
}

Value VMCallerLocation(VM *vm) {
    if (VType(vm->stack.a[-1].v) != VSavedFrame) {
        return MkNull;
    }

    return vm->stack.a[-2].v;
}

static void returnError(void *self, Writer w) {
    FREE(FPrintf(w, "<RETURN>"));
}
static void breakError(void *self, Writer w) {
    intptr_t n = (intptr_t)self;
    FREE(FPrintf(w, "<BREAK %zd>", n));
}
static void continueError(void *self, Writer w) {
    intptr_t n = (intptr_t)self;
    FREE(FPrintf(w, "<CONTINUE %zd>", n));
}

IMPLEMENT_CUSTOM(Error, VMReturnError, void)
    .Error = returnError
END_IMPLEMENT
IMPLEMENT_CUSTOM(Error, VMBreakError, void)
    .Error = breakError
END_IMPLEMENT
IMPLEMENT_CUSTOM(Error, VMContinueError, void)
    .Error = continueError
END_IMPLEMENT
