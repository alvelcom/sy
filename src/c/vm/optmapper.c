// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "richtext/doc.h"
#include "vm/command.h"
#include "vm/type_error.h"

#define ERRORF(msg, ...) MkVMErrorf(vm, "%s: " msg, commandName, ##__VA_ARGS__)

static const Str _showHelp = S("show help");
#define ErrShowHelp MkStaticError(_showHelp)

static Error set(VM *vm, Str commandName, ArgDst *dst, CONSUME Value v) {
    if (dst->fmtCmd.tab) {
        VMArgsSave(vm, 1);

        vm->argstack.a[0].v = v;
        Error err = ICALL(dst->fmtCmd, From, vm, 1);
        if (err.tab) {
            if (dst->name.len == 0) {
                return err;
            }
            defer { FREE(err); }
            return ERRORF("bad %s argument: %w", dst->name, err);
        }
        v = MTake(&vm->argstack.a[0]);
        VMArgsRestore(vm);
    }

    VarRef vr = FollowVarLoc(vm, dst->varLoc);
    MSet(vr.mem, v);
    return NoError;
}

static Error append(VM *vm, Str commandName, ArgDst *dst, CONSUME Value v) {
    if (dst->fmtCmd.tab) {
        VMArgsSave(vm, 1);

        vm->argstack.a[0].v = v;
        Error err = ICALL(dst->fmtCmd, From, vm, 1);
        if (err.tab) {
            return err;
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

static Error handleGroup(
    VM *vm, Str commandName,
    OptMapper *om, ArgGroup *ag, bool lastGroup,
    ExValues args, ExIter *pos
) {
    bool hasElipsis = ag && ag->elipsis.varLoc.tab != NULL;
    i32 dashes = 0;
    i32 count = 0;

    for (; ExIterIsValid(args, *pos); ExIterRNext(args, pos)) {
        Value cur = ExIterTake(args, *pos);
        if (VEqualStr(cur, S("--"))) {
            
            // Dash separator (--) handling

            if (!ag) {
                return ERRORF(
                    "unexpected '--' in a command that takes no positional arguments"
                );
            }

            dashes++;
            if (!lastGroup && dashes == 1) {
                VRelease(cur);
                om = NULL; // stop processing options
                continue;
            } else if (!lastGroup && dashes == 2) {
                // second dashes means the group has ended
                VRelease(cur);
                break;
            } else {
                // this is the last group and all dashes are threated as
                // positional args.

                // fallthrough
            }
        } else if (om != NULL && VHasPrefixStr(cur, S("-"))) {

            // Option handling

            if (VHasPrefixStr(cur, S("--"))) {
            }
            Value2 split = VCompoundSplitOption(vm->zone, cur);
            defer { VRelease(split._1);}

            Str name = VStrRef(&split._1);
            OptKV *kv = findOptArg(om, name);
            if (!kv) {
                VRelease(split._2);
                if (StrEqual(name, S("--help")) || StrEqual(name, S("-h"))) {
                    return ErrShowHelp;
                }
                return ERRORF("option %+s is not found", name);
            }
            if (VZero(split._2)) {
                if (kv->isBool) {
                    split._2 = MkBool(true);
                } else {
                    if (!ExIterRNext(args, pos)) {
                        return ERRORF("option %+s expects a parameter", name);
                    }
                    split._2 = ExIterTake(args, *pos);
                }
            }
                
            Error err = set(vm, commandName, &kv->dst, split._2);
            if (err.tab) {
                defer { FREE(err); }
                return ERRORF("bad value for %s: %w", name, err);
            }
            continue;
        } 

        if (ag == NULL) {
            defer { VRelease(cur); }
            return ERRORF(
                "command expects no arguments, but %v was given",
                MkIface(ValueTI, &cur)
            );
        }

        // Positional arguments handling
        ArgDst *dst = NULL;
        bool useAppend = false;
        if (count < ag->head.len) {
            dst = &IDX(ag->head, count);
        } else if (count - ag->head.len < ag->optional.len) {
            dst = &IDX(ag->optional, count - ag->head.len); 
        } else if (hasElipsis) {
            dst = &ag->elipsis;
            useAppend = true;
        } else {
            VRelease(cur);
            return ERRORF(
                "too many arguments: got %d, but expected %s %d",
                count + 1,
                ag->optional.len ? S("at most") : S("exactly"),
                ag->head.len + ag->optional.len
            );
        }
        Error err = (useAppend ? append : set)(vm, commandName, dst, cur);
        if (err.tab) {
            return err;
        }
        count++;
    }

    if (ag && count < ag->head.len) {
        return ERRORF(
            "got %d arguments, but there should be %s %d",
            count,
            ag->optional.len || hasElipsis ? S("at least") : S("exactly"),
            ag->head.len
        );
    }

    return NoError;
}

Error OptMapperProcess(OptMapper *om, VM *vm, ExValues args) {
    Str commandName = om->name;
    ExIter pos = ExIterRBegin(args);

    i32 i = 0;
    if (om->shortOpts.len + om->longOpts.len > 0) {
        bool last = om->groups.len <= 1;
        ArgGroup *ag = om->groups.len == 0 ? NULL : &om->groups.a[0];
        Error err = handleGroup(vm, om->name, om, ag, last, args, &pos);
        if (err.tab) {
            if (ErrEq(err, ErrShowHelp)) {
                TRY(SinkPutDoc(&vm->out, MkIface(OptMapperDoc, om)));
            }
            return err;
        }

        i = 1;
    } else if (ExIterIsValid(args, pos)) {
        Value v = ExIterBorrow(args, pos);
        if (VIsStr(v) && (
            VStrEqual(v, MkIStrLit("--help")) || VStrEqual(v, MkIStrLit("-h"))
        )) {
            TRY(SinkPutDoc(&vm->out, MkIface(OptMapperDoc, om)));
            return ErrShowHelp;
        }
    }

    for (; i < om->groups.len; i++) {
        bool last = i == om->groups.len - 1;
        Error err = handleGroup(vm, om->name, NULL, &IDX(om->groups, i), last, args, &pos);
        if (err.tab) {
            return err;
        }

        if (!last && !ExIterIsValid(args, pos)) {
            return ERRORF(
                "only %d out of %d argument groups are present",
                i + 1, om->groups.len
            );
        }  
    }

    if (ExIterIsValid(args, pos)) {
        Value v = ExIterBorrow(args, pos);
        return ERRORF(
            "got an unexpected argument: %v",
            MkIface(ValueTI, &v)
        );
    }

    return NoError;
}

static Error optMapperRun(void *self, VM *vm) {
    OptMapper *om = self;

    if (om->frame.stackSize >= 0) {
        VMEnterFrame(vm, om->frame);
    }

    Error err = OptMapperProcess(om, vm, vm->argstack);
    VMArgsRestore(vm);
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

    Error err = OptMapperProcess(
        om, vm, SUBSLICE(vm->argstack, inLen, vm->argstack.len)
    );
    if (err.tab) {
        VMArgsRestore(vm);
        VMLeave(vm);
        return ErrSkip(err, ErrShowHelp);
    }

    vm->argstack.len = inLen;
    RETURN_TAILCALL(om->cmd, RunStack, vm, inLen);
}

static Error optMapperClosure(void *self, VM *vm) {
    OptMapper *om = self;

    Error err = OptMapperProcess(om, vm, vm->argstack);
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

static Error help(void *self, RichBlock b) {
    OptMapper *om = self;

    i32 indent = 4;
    Style indented = MkIface(IndentStyle, &indent);

    TRY(RichPrintln(b, BOLD, S("NAME")));
    TRY(DumpInRichBlock(b, indented, MkFunc(Doc, funcName, om)));

    if (om->synopsis.tab) {
        TRY(RichPrintln(b, BOLD, S("\nSYNOPSIS")));
        TRY(DumpInRichBlock(b, indented, om->synopsis));
    }
    if (om->description.tab) {
        TRY(RichPrintln(b, BOLD, S("\nDESCRIPTION")));
        TRY(DumpInRichBlock(b, indented, om->description));
    }
    if (om->options.tab) {
        TRY(RichPrintln(b, BOLD, S("\nOPTIONS")));
        TRY(DumpInRichBlock(b, indented, om->options));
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
