// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/unicode.h"

#include "richtext/doc.h"
#include "vm/command.h"
#include "vm/type_error.h"

#define ERRORF(commandName, msg, ...) MkVMErrorf(vm, "%s: " msg, commandName, ##__VA_ARGS__)

static const Str _showHelp = S("show help");
#define ErrShowHelp MkStaticError(_showHelp)

static Error set(VM *vm, Str commandName, Str argName, ArgDst *dst, CONSUME Value v) {
    if (dst->fmtCmd.tab) {
        VMArgsSave(vm, 1);

        vm->argstack.a[0].v = v;
        Error err = ICALL(dst->fmtCmd, From, vm, 1);
        if (err.tab) {
            if (argName.len == 0) {
                return err;
            }
            defer { FREE(err); }
            return ERRORF(commandName, "bad %s argument: %w", argName, err);
        }
        v = MTake(&vm->argstack.a[0]);
        VMArgsRestore(vm);
    }

    VarRef vr = FollowVarLoc(vm, dst->varLoc);
    MSet(vr.mem, v);
    return NoError;
}

static Error append(VM *vm, Str commandName, Str argName, ArgDst *dst, CONSUME Value v) {
    if (dst->fmtCmd.tab) {
        VMArgsSave(vm, 1);

        vm->argstack.a[0].v = v;
        Error err = ICALL(dst->fmtCmd, From, vm, 1);
        if (err.tab) {
            if (argName.len == 0) {
                return err;
            }
            defer { FREE(err); }
            return ERRORF(commandName, "bad %s argument: %w", argName, err);
        }
        v = MTake(&vm->argstack.a[0]);
        VMArgsRestore(vm);
    }

    VarRef vr = FollowVarLoc(vm, dst->varLoc);
    MSet(vr.mem, VListAppend(vm->zone, MTake(vr.mem), v));
    return NoError;
}

static OptKV *findOptArg(OptMapper *om, Str key) {
    assert(StrHasPrefix(key, S("-")));

    OptKVs opts;
    if (StrHasPrefix(key, S("--"))) {
        opts = om->longOpts;
        key = SUBSLICE(key, S("--").len, key.len);
    } else {
        opts = om->shortOpts;
        key = SUBSLICE(key, S("-").len, key.len);
    }

    for (i32 i = 0; i < opts.len; i++) {
        if (StrEqual(key, opts.a[i].name)) {
            return &opts.a[i];
        }
    }
    return NULL;
}

static Error consumeOptions(OptMapper *om, VM *vm, i32 inLen) {
    for (;;) {
        Value cur = VMArgsPeek(vm, inLen);
        if (!VIsStr(cur)) {
            return NoError;
        }
        Str s = VStrRef(&cur);
        if (s.len == 0 || s.a[0] != '-') {
            return NoError;
        }
        if (StrEqual(s, S("--"))) {
            VRelease(VMArgsPop(vm, inLen));
            return NoError;
        }

        cur = VMArgsPop(vm, inLen);
        Value2 split = VCompoundSplitOption(vm->zone, cur);
        defer { VRelease(split._1);}

        Str name = VStrRef(&split._1);
        OptKV *kv = findOptArg(om, name);
        if (!kv) {
            VRelease(split._2);
            if (StrEqual(name, S("--help")) || StrEqual(name, S("-h"))) {
                return ErrShowHelp;
            }
            return ERRORF(om->name, "unknown option %q", name);
        }
        if (VZero(split._2)) {
            if (kv->isBool) {
                split._2 = MkBool(true);
            } else {
                split._2 = VMArgsPop(vm, inLen);
                if (VType(split._2) == VEnd) {
                    return ERRORF(om->name, "option %+s expects a parameter", name);
                }
            }
        }

        TRY(set(vm, om->name, name, &kv->dst, split._2));
    }
    Panicf("not reachable");
}

static Error consumeArgs(OptMapper *om, VM *vm, i32 inLen) {
    for (i32 i = 0; i < om->head.len; i++) {
        Value arg = VMArgsPop(vm, inLen);
        if (VType(arg) == VEnd) {
            return ERRORF(
                om->name, "no enough arguments provided: only %d out of %d",
                i, om->head.len
            );
        }
        TRY(set(vm, om->name, om->head.a[i].name, &om->head.a[i], arg));
    }
    for (i32 i = 0; i < om->optional.len; i++) {
        Value arg = VMArgsPop(vm, inLen);
        if (VType(arg) == VEnd) {
            return NoError;
        }
        TRY(set(vm, om->name, om->optional.a[i].name, &om->optional.a[i], arg));
    }
    if (om->leaveElipsis || ExValuesIsEmpty(vm->argstack)) {
        return NoError;
    }

    if (om->elipsis.varLoc.tab == NULL) {
        return ERRORF(om->name, "too many arguments provided");
    }

    if (om->elipsis.fmtCmd.tab != NULL) {
        for (;;) {
            Value next = VMArgsPop(vm, inLen);
            if (VType(next) == VEnd) {
                return NoError;
            }
            TRY(append(vm, om->name, om->elipsis.name, &om->elipsis, next));
        }
        Panicf("not reachable");
    }

    Value elipsis = ExIterRListTake(
        vm->zone, vm->argstack,
        ExIterRBegin(vm->argstack), ExIterRLast(vm->argstack)
    );
    MCleanAll(E2Ms(SHIFT(vm->argstack, inLen)));
    vm->argstack.len = inLen;
    return set(vm, om->name, om->elipsis.name, &om->elipsis, elipsis);
}

Error OptMapperProcess(OptMapper *om, VM *vm, i32 inLen) {
    if (om->shortOpts.len + om->longOpts.len > 0) {
        Error err = consumeOptions(om, vm, inLen);
        if (err.tab) {
            if (ErrEq(err, ErrShowHelp)) {
                TRY(SinkPutDoc(&vm->out, MkIface(OptMapperDoc, om)));
            }
            return err;
        }
    }

    return consumeArgs(om, vm, inLen);
}

static Error optMapperRun(void *self, VM *vm) {
    OptMapper *om = self;

    if (om->frame.stackSize >= 0) {
        VMEnterFrame(vm, om->frame);
    }

    Error err = OptMapperProcess(om, vm, 0);
    if (err.tab || !om->leaveElipsis) {
        VMArgsRestore(vm);
    }
    if (err.tab) {
        if (om->frame.stackSize >= 0) {
            VMLeave(vm);
        }
        return ErrSkip(err, ErrShowHelp);
    }

    RETURN_TAILCALL(om->cmd, Run, vm);
}

static Error optMapperRunStack(void *self, VM *vm, i32 inLen) {
    OptMapper *om = self;

    VMEnterFrame(vm, om->frame);

    Error err = OptMapperProcess(om, vm, inLen);
    if (err.tab) {
        VMArgsRestore(vm);
        VMLeave(vm);
        return ErrSkip(err, ErrShowHelp);
    }

    RETURN_TAILCALL(om->cmd, RunStack, vm, inLen);
}

static Error optMapperClosure(void *self, VM *vm) {
    OptMapper *om = self;

    Error err = OptMapperProcess(om, vm, 0);
    VMArgsRestore(vm);

    if (err.tab) {
        VMLeave(vm);
        return ErrSkip(err, ErrShowHelp);
    }

    RETURN_TAILCALL(om->cmd, Run, vm);
}

static Str summary(void *self) {
    OptMapper *om = self;
    return om->summary;
}

static Error funcName(void *self, RichBlock b) {
    OptMapper *om = self;
    if (om->summary.len == 0) {
        return RichPrintln(b, om->name);
    }
    return RichPrintln(b, om->name, S(" — "), om->summary);
}

static Error funcArg(ArgDst opt, bool optional, bool expand, RichBlock b) {
    if (optional) {
        TRY(RichPrint(b, S("[")));
    }
    if (opt.fmt.len > 0) {
        TRY(RichPrint(b, S("("), ITALIC, opt.fmt, S(")")));
    }
    if (opt.name.len > 0) {
        TRY(RichPrint(b, UNDERLINE, opt.name));
    } else {
        TRY(RichPrint(b, UNDERLINE, expand ? S("args") : S("arg")));
    }
    if (expand) {
        TRY(RichPrint(b, S("...")));
    }
    if (optional) {
        TRY(RichPrint(b, S("]")));
    }
    RichPrint(b, S(" "));
    return NoError;
}

static Error funcArgs(ArgDsts opts, bool optional, RichBlock b) {
    for (i32 i = 0; i < opts.len; i++) {
        TRY(funcArg(opts.a[i], optional, false, b));
    }
    return NoError;
}

static Error funcSynopsisInner(void *self, RichBlock b) {
    OptMapper *om = self;

    for (i32 i = 0; i < om->shortOpts.len; i++) {
        OptKV opt = om->shortOpts.a[i];
        TRY(RichPrint(b, S("[-"), STICKY, opt.name));
        if (opt.dst.fmt.len > 0 && !StrEqual(opt.dst.fmt, S("bool"))) {
            TRY(RichPrint(b, S(" ("), ITALIC, opt.dst.fmt, S(")] ")));
        } else {
            TRY(RichPrint(b, S("] ")));
        }
    }

    for (i32 i = 0; i < om->longOpts.len; i++) {
        OptKV opt = om->longOpts.a[i];
        TRY(RichPrint(b, S("[--"), opt.name));
        if (opt.dst.fmt.len > 0 && !StrEqual(opt.dst.fmt, S("bool"))) {
            TRY(RichPrint(b, S(" ("), ITALIC, opt.dst.fmt, S(")] ")));
        } else {
            TRY(RichPrint(b, S("] ")));
        }
    }

    TRY(funcArgs(om->head, false, b));
    TRY(funcArgs(om->optional, true, b));
    if (om->elipsis.varLoc.tab != NULL) {
        TRY(funcArg(om->elipsis, false, true, b));
    }

    return RichPrint(b, S("\n"));
}

static Error funcSynopsis(void *self, RichBlock b) {
    OptMapper *om = self;

    TRY(RichPrint(b, BOLD, om->name, S(" ")));

    i32 indent = 1 + StrMonoWidth(om->name);
    if (indent > 10) {
        indent = 4;
    }
    Style indented = MkIface(IndentStyle, &indent);
    return DumpInRichBlock(b, indented, MkFunc(Doc, funcSynopsisInner, om));
}

static Error funcOption(Str type, OptKV opt, isize maxLen, RichBlock b) {
    TRY(RichPrint(
        b,
        BOLD, type,
        BOLD, STICKY,
        opt.name,
        F(.width = maxLen - StrMonoWidth(opt.name) - type.len), EmptyStr
    ));
    if (opt.dst.fmt.len > 0) {
        TRY(RichPrint(b, S("("), ITALIC, opt.dst.fmt, S(") ")));
    }
    if (opt.dst.summary.len > 0) {
        i32 indent = 4;
        Style indented = MkIface(IndentStyle, &indent);
        TRY(DumpInRichBlock(b, indented, MkIface(StrDoc, &opt.dst.summary)));
    }
    return RichPrint(b, S("\n"));
}

static Error funcOptions(void *self, RichBlock b) {
    OptMapper *om = self;

    isize maxLen = 2;
    for (i32 i = 0; i < om->longOpts.len; i++) {
        maxLen = MAX(maxLen, 2 + StrMonoWidth(om->longOpts.a[i].name));
    }

    maxLen += 4;

    for (i32 i = 0; i < om->shortOpts.len; i++) {
        TRY(funcOption(S("-"), om->shortOpts.a[i], maxLen, b));
    }

    for (i32 i = 0; i < om->longOpts.len; i++) {
        TRY(funcOption(S("--"), om->longOpts.a[i], maxLen, b));
    }

    return NoError;
}

static Error help(void *self, RichBlock b) {
    OptMapper *om = self;

    i32 indent = 4;
    Style indented = MkIface(IndentStyle, &indent);

    TRY(RichPrintln(b, BOLD, S("NAME")));
    TRY(DumpInRichBlock(b, indented, MkFunc(Doc, funcName, om)));

    TRY(RichPrintln(b, BOLD, S("\nSYNOPSIS")));
    if (om->synopsis.tab) {
        TRY(DumpInRichBlock(b, indented, om->synopsis));
    } else {
        TRY(DumpInRichBlock(b, indented, MkFunc(Doc, funcSynopsis, om)));
    }
    if (om->description.tab) {
        TRY(RichPrintln(b, BOLD, S("\nDESCRIPTION")));
        TRY(DumpInRichBlock(b, indented, om->description));
    }
    if (om->options.tab) {
        TRY(RichPrintln(b, BOLD, S("\nOPTIONS")));
        TRY(DumpInRichBlock(b, indented, om->options));
    } else if (om->longOpts.len + om->shortOpts.len > 0) {
        TRY(RichPrintln(b, BOLD, S("\nOPTIONS")));
        TRY(DumpInRichBlock(b, indented, MkFunc(Doc, funcOptions, om)));
    }
    return NoError;
}

IMPLEMENT(Doc, OptMapper)
    .Dump = help
END_IMPLEMENT

IMPLEMENT_CUSTOM(Cmd, OptMapperCmd, OptMapper)
    .Doc = &OptMapperDoc,

    .Run     = optMapperRun,
    .Summary = summary,
END_IMPLEMENT

IMPLEMENT_CUSTOM(Cmd, OptMapperCmd_Stack, OptMapper)
    .Doc = &OptMapperDoc,

    .Run     = optMapperRun,
    .Summary = summary,
END_IMPLEMENT

IMPLEMENT_CUSTOM(Cmd, OptMapperCmd_Both, OptMapper)
    .Doc = &OptMapperDoc,

    .Run      = optMapperRun,
    .RunStack = optMapperRunStack,
    .Summary  = summary,
END_IMPLEMENT

IMPLEMENT_CUSTOM(Cmd, OptMapperClosureCmd, OptMapper)
    .Doc = &OptMapperDoc,

    .Run     = optMapperClosure,
    .Summary = summary,
END_IMPLEMENT
