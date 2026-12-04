// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/hash.h"
#include "core/defer.h"
#include "core/reflection.h"
#include "core/unicode.h"

#include "richtext/doc.h"
#include "vm/value.h"
#include "vm/command.h"

/*
 * Router Command
 */
CmdName *CmdRouterFindNoRec(CmdRouter *router, u32 hash, Str name) {
    for (i32 j = 0; j < router->cmds.len; j++) {
        if (likely(hash != IDX(router->hashes, j))) {
            continue;
        }
        if (!StrEqual(name, IDX(router->cmds, j).name)) {
            continue;
        }

        return &IDX(router->cmds, j);
    }
    return NULL;
}

static CmdName *cmdRouterFind(CmdRouter *router, u32 hash, Str name) {
    CmdName *result = CmdRouterFindNoRec(router, hash, name);
    if (result) {
        return result;
    }

    CmdRouter *parent = CAST(router->default_, CmdRouterCmd);
    if (parent) {
        return cmdRouterFind(parent, hash, name);
    }
    return NULL;
}

CmdName *CmdRouterFind(CmdRouter *router, Str name) {
    return cmdRouterFind(router, HashStr(name), name);
}

CmdRouter *CmdRouterCopy(Arena *a, CmdRouter *router) {
    assert(router->hashes.len == router->cmds.len);

    ARENA_NEW(a, CmdRouter, out) {
        .name = router->name,
        .cmds = ARENA_COPY_SLICE(a, CmdNames, router->cmds),
        .hashes = ARENA_COPY_SLICE(a, u32s, router->hashes),
        .default_ = router->default_,
    };

    return out;
}

Cmd CmdRouterTrueFallback(CmdRouter *router) {
    if (!router) {
        return (Cmd){};
    }
    CmdRouter *next = CAST(router->default_, CmdRouterCmd);
    if (next) {
        return CmdRouterTrueFallback(next);
    }
    return router->default_;
}

void CmdRouterRehash(CmdRouter *r) {
    assert(r->hashes.len == r->cmds.len);

    for (i32 i = 0; i < r->cmds.len; i++) {
        IDX(r->hashes, i) = HashStr(IDX(r->cmds, i).name);
    }
}

void CmdRouterRehashRecursively(CmdRouter *r) {
    assert(r->hashes.len == r->cmds.len);

    for (i32 i = 0; i < r->cmds.len; i++) {
        CmdName *cn = &IDX(r->cmds, i);
        u32 hash = HashStr(cn->name);
        if (IDX(r->hashes, i) == hash) {
            continue;
        }
        IDX(r->hashes, i) = hash;

        CmdRouter *child = CAST(cn->cmd, CmdRouterCmd);
        if (child) {
            CmdRouterRehashRecursively(child);
        }
    }

    CmdRouter *child = CAST(r->default_, CmdRouterCmd);
    if (child) {
        CmdRouterRehashRecursively(child);
    }
}

void CmdRouterAdd(Arena *a, CmdRouter *router, Str name, Cmd cmd) {
    assert(router->hashes.len == router->cmds.len);
    APPEND_ARENA(a, router->hashes, HashStr(name));
    APPEND_ARENA(a, router->cmds, (CmdName){
        .name = name,
        .cmd = cmd,
    });
}

static Error routerRun(void *self, VM *vm) {
    CmdRouter *cm = self;
    assert(cm);

    if (vm->argstack.len == 0) {
        if (!cm->default_.tab) {
            VMArgsRestore(vm);
            return Errorf("cmd", "%s: need a subcommand name", cm->name);
        }
        return ICALL(cm->default_, Run, vm);
    }
    
    MemValue *top = &LAST(vm->argstack);
    if (!VIsStr(top->v)) {
        if (!cm->default_.tab) {
            VMArgsRestore(vm);
            return Errorf(
                "cmd", "%s: expected subcommand name, but got %s instead: %v",
                cm->name, VTypeName(top->v), MkIface(ValueFormatter, &top->v)
            );
        }

        RETURN_TAILCALL(cm->default_, Run, vm);
    }

    Str first = VStrRef(&top->v);
    u32 hash = HashStr(first);

    CmdName *n = CmdRouterFindNoRec(cm, hash, first);
    if (n != NULL) {
        MClean(top);
        vm->argstack.len--;
        RETURN_TAILCALL(n->cmd, Run, vm);
    }

    if (StrEqual(first, S("--help")) || StrEqual(first, S("-h"))) {
        defer { VMArgsRestore(vm); }
        return SinkPutDoc(&vm->out, (Doc){ &CmdRouterDoc, self });
    }

    if (!cm->default_.tab) {
        defer { VMArgsRestore(vm); }
        return Errorf("cmd", "%s: no such subcommand %+q", cm->name, first);
    }

    RETURN_TAILCALL(cm->default_, Run, vm);
}

static Str routerSummary(void *self) {
    CmdRouter *router = self;
    return router->summary;
}

static Error routerHelpName(void *self, RichBlock b) {
    CmdRouter *router = self;
    if (router->summary.len > 0) {
        return RichPrintln(b, router->name, S(" — "), router->summary);
    } else {
        return RichPrintln(b, router->name);
    }
}

static Error routerHelpSynopsis(void *self, RichBlock b) {
    CmdRouter *router = self;

    if (router->imported) {
        return RichPrintln(b, S("import "), BOLD, router->name);
    } else {
        TRY(RichPrintln(b, BOLD, router->name, S(" <subcommand> ...")));

        OptMapper *om = CmdCastToOptMapper(router->default_);
        if (om != NULL && om->synopsis.tab) {
            TRY(RichPrintln(b, S("\nor fallback to\n")));
            TRY(ICALL(om->synopsis, Dump, b));
        }
        return NoError;
    }
}

static Error routerHelpSubcommands(void *self, RichBlock b) {
    CmdRouter *router = self;
    i32 maxLen = 0;
    for (i32 i = 0; i < router->cmds.len; i++) {
        CmdName *sub = &IDX(router->cmds, i);
        if (sub->skip) {
            continue;
        }
        maxLen = MAX((isize)maxLen, StrMonoWidth(sub->name));
    }

    Str fallback = S("<fallback>");
    OptMapper *om = CmdCastToOptMapper(router->default_);
    if (om != NULL) {
        maxLen = MAX((isize)maxLen, fallback.len);
    }
    maxLen += 4;

    bool isFunc = router->builtin || router->imported;
    i32 indent = 4;
    for (i32 i = 0; i < router->cmds.len; i++) {
        CmdName *sub = &IDX(router->cmds, i);
        if (sub->skip) {
            continue;
        }

        if (isFunc && !router->dontPrefix) {
            TRY(RichPrint(b, BOLD, router->name, S(" ")));
        }
        TRY(RichPrint(
            b,
            BOLD, sub->name,
            F(.width=maxLen - sub->name.len + 1), EmptyStr
        ));
        if (sub->cmd.tab->Summary) {
            Str summary = ICALL(sub->cmd, Summary);
            TRY(DumpInRichBlock(
                b, MkIface(IndentStyle, &indent),
                MkIface(StrDoc, &summary)
            ));
        }
        TRY(RichPrint(b, S("\n")));
    }
    if (om != NULL) {
        TRY(RichPrint(
            b,
            ITALIC, fallback,
            F(.width=maxLen - fallback.len + 1), EmptyStr
        ));
        if (om->summary.len > 0) {
            TRY(DumpInRichBlock(
                b, MkIface(IndentStyle, &indent),
                MkIface(StrDoc, &om->summary)
            ));
        }
        TRY(RichPrint(b, S("\n")));
    }
    return NoError;
}

static Error routerHelp(void *self, RichBlock b) {
    CmdRouter *router = self;

    i32 indent = 4;
    Style indented = MkIface(IndentStyle, &indent);

    TRY(RichPrintln(b, BOLD, S("NAME")));
    TRY(DumpInRichBlock(b, indented, MkFunc(Doc, routerHelpName, router)));

    if (!router->builtin) {
        TRY(RichPrintln(b, BOLD, S("\nSYNOPSIS")));
        TRY(DumpInRichBlock(b, indented, MkFunc(Doc, routerHelpSynopsis, router)));
    }

    if (router->prologue.tab) {
        TRY(RichPrintln(b, BOLD, S("\nDESCRIPTION")));
        TRY(DumpInRichBlock(b, indented, router->prologue));
    }

    bool isFunc = router->imported || router->builtin;
    TRY(RichPrintln(b, BOLD, isFunc ? S("\nFUNCTIONS") : S("\nSUBCOMMANDS")));
    TRY(DumpInRichBlock(b, indented, MkFunc(Doc, routerHelpSubcommands, router)));

    OptMapper *om = CmdCastToOptMapper(router->default_);
    if (om != NULL && om->options.tab) {
        TRY(RichPrintln(b, BOLD, S("\nFALLBACK OPTIONS")));
        TRY(DumpInRichBlock(b, indented, om->options));
    }
    if (router->epilogue.tab) {
        TRY(RichPrintln(b, BOLD, S("\nEPILOGUE")));
        TRY(DumpInRichBlock(b, indented, router->epilogue));
    }
    return NoError;
}

IMPLEMENT(Doc, CmdRouter)
    .Dump = routerHelp,
END_IMPLEMENT
IMPLEMENT(Cmd, CmdRouter)
    .Doc = &CmdRouterDoc,
    .Run = routerRun,
    .Summary = routerSummary,
END_IMPLEMENT

/*
 * FrameMapper
 */
static Error frameMapperRun(void *self, VM *vm) {
    FrameMapper *fm = self;

    MemValues parent = vm->stack;
    VMEnterFrame(vm, fm->frame);
    for (i32 i = 0; i < fm->map.len; i++) {
        i32 from = fm->map.a[i];
        if (from >= 0) {
            IDX(vm->stack, i).v = MBorrow(&IDX(parent, from));
        }
    }

    RETURN_TAILCALL(fm->cmd, Run, vm);
}

IMPLEMENT(Cmd, FrameMapper)
    .Run = frameMapperRun,
END_IMPLEMENT

/*
 * Testing Stub
 */
static Error cmdTestRun(void *self, VM *vm) {
    CmdTest *t = self;
    assert(t);

    t->calls++;
    if (t->printArgs) {
        Printf("CmdTest args:\n");
        for (i32 i = 0; i < vm->argstack.len; i++) {
            Printf("%2d: %v\n", IDX(vm->argstack, i));
        }
        Printf("\n");
    }

    VMArgsRestore(vm);
    return NoError;
}
TYPE_INFO_FIELDS(CmdTest)
    TIFIELD(CmdTest, calls, &i32TI),
    TIFIELD(CmdTest, printArgs, &boolTI),
END_TYPE_INFO_FIELDS
IMPLEMENT(Cmd, CmdTest)
    .Run = cmdTestRun,
END_IMPLEMENT

//
// CD
//
static Error cdRun(void *self, VM *vm) {
    defer { VMArgsRestore(vm); }

    Value dir = {};
    if (vm->argstack.len == 0) {
        ZStr path = S("/\0");
        char *home = getenv("HOME");
        if (home != NULL && *home != '\0') {
            path = InplaceStr(home);
        }
        dir = VChangeDir(vm->zone, MBorrow(&vm->cwd), path);
    } else if (vm->argstack.len == 1) {
        Value name = MBorrow(&vm->argstack.a[0]);

        Value found = {};
        defer { VRelease(found); }
        if (VType(name) == VXStr) {
            found = VDirGlobSingle(MBorrow(&vm->cwd), name);
            TRY(AS(found, Error));
            name = found;
        }
        if (!VIsStr(name)) {
            return Errorf(
                "dir", "cd: expected a string argument, but got %s",
                VTypeName(name)
            );
        }
        Str path = VStrRef(&name);
        dir = VChangeDir(vm->zone, MBorrow(&vm->cwd), path);
    } else {
        return Errorf("dir", "cd: too many arguments");
    }

    TRY(AS(dir, Error));
    MSet(&vm->cwd, dir);
    return NoError;
}

TYPE_INFO_EMPTY_IFACE(CDCmd);
IMPLEMENT_PROTO(Cmd, CDCmd, Empty);
IMPLEMENT_CUSTOM(Cmd, CDCmd, Empty)
    .selfTI = &CDCmdEmptyTI,
    .Run = cdRun,
END_IMPLEMENT
Cmd CmdCD = {&CDCmd, 0};

//
// Wraps
//

struct ALIGN32 SWrap {
    STORED_NORMAL_HEADER;
    Value location;
    MemValue cmd;
    MemValue args[];
};

Value MkWrapCmd(VM *vm, CONSUME Value cmd, Value location) {
    if (vm->argstack.len == 0) {
        VMArgsRestore(vm);
        return cmd;
    }

    CmdRouter *router = CAST(AS(cmd, Cmd), CmdRouterCmd);
    if (router) {
        Value arg = VMArgsPop(vm, 0);
        if (VType(arg) == VEnd) {
            VMArgsRestore(vm);
            return cmd;
        }

        Arena a = {};
        defer { FreeArena(&a); }

        Str name = VStrRefEx(&a, &arg);
        CmdName *cn = CmdRouterFind(router, name);
        if (cn) {
            VRelease(arg);
            return MkWrapCmd(vm, PackIface(cn->cmd), location);
        }
        
        Cmd parent = router->default_;
        while (parent.tab == &CmdRouterCmd) {
            parent = CAST(parent, CmdRouterCmd)->default_;
        }
        if (!parent.tab) {
            VMArgsRestore(vm);
            if (router->name.len > 0) {
                return PackIface(Errorf(
                    "wrap", "%+q doesn't have subcommand %+q",
                    router->name, name
                ));
            } else {
                return PackIface(Errorf("wrap", "command %+q is not found", name));
            }
        }

        VMArgsPush(vm, arg);
    }

    i32 len = vm->argstack.len;
    i32 size = ZSIZEOF(struct SWrap) + len;
    struct SWrap *s = (void *)ZAlloc(vm->zone, VWrapCmd, size);
    s->refsBegin = ZOFFSETOF(struct SWrap, cmd);
    s->refsEnd = size;

    s->cmd.v = VUnBorrow(cmd);
    s->location = location;
    MMoveAll((MemValues){ s->args, len }, E2Ms(vm->argstack));
    VMArgsRestore(vm);

    return (Value){ .ref = {
        .hdr = VTNormalHdr(VWrapCmd),
        .data = len,
        .ptr = (void *)s,
    }};
}

struct ALIGN32 SClosure {
    STORED_NORMAL_HEADER;
    VMFrameInfo frame;
    i32 stackCopySize;
    MemValue cmd;
    MemValue stack[];
};

union VClosureData {
    u32 data;
    struct {
        u16  stackSize;
        u16  stackCopySize : 15;
        bool hasHeap       : 1;
    };
};
static_assert(sizeof(union VClosureData) == 4);

Value MkClosure(
    Zone *z, CONSUME Value cmd, VMFrameInfo fi, MemValues stack
) {
    assert(stack.len <= fi.stackSize);

    if (fi.heapSize) {
        stack = SUBSLICE(stack, 1, stack.len);
    }

    while (stack.len > 0 && VZero(LAST(stack).v)) {
        stack.len--;
    }

    i32 size = ZSIZEOF(struct SClosure) + stack.len;
    struct SClosure *s = (void *)ZAlloc(z, VClosure, size);
    s->refsBegin = ZOFFSETOF(struct SClosure, cmd);
    s->refsEnd = size;
    s->frame = fi;
    s->stackCopySize = stack.len;
    s->cmd.v = cmd;
    MCopyAll((MemValues){ s->stack, stack.len }, stack);

    union VClosureData data = {
        .stackSize     = MIN(fi.stackSize, UINT16_MAX),
        .stackCopySize = MIN(stack.len,    UINT16_MAX >> 1),
        .hasHeap       = fi.heapSize,
    };

    return (Value){.ref = {
        .hdr = VTNormalHdr(VClosure),
        .data = data.data,
        .ptr = (void *)s
    }};
}

static inline struct SClosure *getClosureData(Value func) {
    assert(VType(func) == VClosure);
    struct SClosure *closure = (void *)VStored(func);
    assert(closure);
    return closure;
}

Error vClosureToJSON(Value in, Writer w) {
    return FPutLit("\"<closure>\"", w);
}
Error vClosureFormat(Value in, struct Format fmt, Writer w) {
    struct SClosure *closure = (void *)VStored(in);
    Cmd cmd = AS(closure->cmd.v, Cmd);
    OptMapper *om = CmdCastToOptMapper(cmd);
    return FPrintf(w, "<closure %s>", om ? om->name : S("???"));
}
Error vClosurePretty(Value in, RichBlock b) {
    return RichPrint(b, "<closure>");
}

Error vWrapCmdFormat(Value func, struct Format fmt, Writer w) {
    TRY(FPutLit("(wrap ", w));
    struct SWrap *s = (void *)VStored(func);
    TRY(VStrArgWrite(s->cmd.v, w));

    ExValues list = { s->args, func.ref.data };
    for (
        ExIter it = ExIterRBegin(list);
        ExIterIsValid(list, it);
        ExIterRNext(list, &it)
    ) {
        TRY(FPutLit(" ", w));
        Value cur = ExIterBorrow(list, it);
        TRY(VStrArgWrite(cur, w));
    }
    TRY(FPutLit(")", w));
    return NoError;
}
Error vWrapCmdPretty(Value func, RichBlock b) {
    struct SWrap *s = (void *)VStored(func);

    RichList sub = ICALL(b, List, CALL_STYLE);
    RichBlock block = { sub.tab->RichBlock, sub.self };
    Error err = ICALL(sub, Item, (Style){});
    if (err.tab) {
        return ErrJoin(err, ICALL(b, EndList, sub));
    }

    err = ICALL(sub, RichText->Text, (TextStyle){}, S("wrap "));
    if (err.tab) {
        return ErrJoin(err, ICALL(b, EndList, sub));
    }

    err = VStrArgPretty(s->cmd.v, block);
    if (err.tab) {
        return ErrJoin(err, ICALL(b, EndList, sub));
    }

    ExValues list = { s->args, func.ref.data };
    for (
        ExIter it = ExIterRBegin(list);
        ExIterIsValid(list, it);
        ExIterRNext(list, &it)
    ) {
        err = ICALL(sub, Item, (Style){});
        if (err.tab) {
            break;
        }

        Value cur = ExIterBorrow(list, it);
        err = VStrArgPretty(cur, block);
        if (err.tab) {
            break;
        }
    }
    return ErrJoin(err, ICALL(b, EndList, sub));
}

Error VCall(VM *vm, Value func) {
    switch (func.tag) {
    case VTStr:
    case VTIStr:
        VMArgsPush(vm, func);
        return ICALL(vm->global->system, Run, vm);

    case VTRef: {
        switch (VType(func)) {
        case VWrapCmd: {
            MemValues space = VMArgsReserve(vm, func.ref.data);
            struct SWrap *s = (void *)VStored(func);
            MBorrowAll(space, (MemValues){ s->args, func.ref.data });
            vm->fakePC = s->location;
            return VCall(vm, s->cmd.v);
        }

        case VClosure: {
            union VClosureData hdr;
            hdr.data = func.ref.data;
            struct SClosure *closure = getClosureData(func);

            i32 stackSize = likely(hdr.stackSize != UINT16_MAX)
                ? hdr.stackSize : closure->frame.stackSize;
            i32 copySize = likely(hdr.stackCopySize != UINT16_MAX/2)
                ? hdr.stackCopySize : closure->stackCopySize;

            for (i32 i = 0; i < copySize; i++) {
                Stored *s = VStored(closure->stack[i].v);
                if (!s) {
                    return Errorf("closure", "a function can't be called outside it's parent");
                }
            }

            VMEnter(vm, stackSize);
            MBorrowAll(
                SUBSLICE(vm->stack, hdr.hasHeap ? 1 : 0, vm->stack.len),
                (MemValues){ closure->stack, copySize }
            );

            if (hdr.hasHeap) {
                vm->stack.a[0].v = MkHeapFrame(vm->zone, closure->frame.heapSize);
            }
            return VCall(vm, closure->cmd.v);
        }
        default:
        }
        break;
    }

    case VTIface: {
        Cmd cmd = AS(func, Cmd);
        if (cmd.tab) {
            return ICALL(cmd, Run, vm);
        }
        break;
    }

    default: break;
    }

    VMArgsRestore(vm);
    return Errorf("call", "can't call a %s", VTypeName(func));
}

Value VCall1(VM *vm, Value func, CONSUME Value in) {
    Cmd cmd = AS(func, Cmd);
    assert(cmd.tab && cmd.tab->RunStack);

    ExValues oldArgstack = vm->argstack;

    VMArgsSave(vm, 1);
    vm->argstack.a[0].v = in;
    Error err = ICALL(cmd, RunStack, vm, 1);
    if (err.tab) {
        if (vm->argstack.a != oldArgstack.a
            || vm->argstack.len != oldArgstack.len
            || vm->argstack.cap != oldArgstack.cap
        ){ 
            Panicf("stack check: %i messed up the stack", cmd);
        }
        return PackIface(err);
    }
    
    Value out = MTake(&IDX(vm->argstack, 0));
    VMArgsRestore(vm);
    return out;
}

static Error topStackRun(void *self, VM *vm) {
    Value top = MBorrow(&LAST(vm->argstack));
    if (VIsStr(top)) {
        RETURN_TAILCALL(vm->global->system, Run, vm);
    }

    top = VMArgsPop(vm, 0);
    defer { VRelease(top); }
    return VCall(vm, top);
}


TYPE_INFO_EMPTY_IFACE(TopStackCmd);
IMPLEMENT_CUSTOM(Cmd, TopStackCmd, Empty)
    .selfTI = &TopStackCmdEmptyTI,
    .Run = topStackRun
END_IMPLEMENT

static Error leaveRun(void *self, VM *vm) {
    Cmd *cmd = self;
    defer { VMLeave(vm); }

    return ICALL(*cmd, Run, vm);
}
IMPLEMENT_CUSTOM(Cmd, LeaveCmd, Cmd)
    .selfTI = &CmdTI,
    .Run = leaveRun,
END_IMPLEMENT
