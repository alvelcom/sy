// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

/*
 * AST Pass
 *
 * There are several passes:
 *
 *  - Pass 1 finds all function definitions and variables. It determines
 *    variable location type.
 *  - Pass 2 resolves all function calls and propagates locations for vars
 *
 */

#include <stdarg.h>

#include "core/defer.h"
#include "core/fmt.h"
#include "core/hash.h"
#include "core/reflection.h"

#include "ast/printer.h"
#include "asteval/doc.h"
#include "asteval/pass.h"

const Strs SyModifiers = CONST_SLICE(Strs,
     S("help"),

     S("ignore!"),
     S("merge!"),
     S("mute!"),
     S("noerr!"),
     S("noout!"),
     S("time!"),
     S("try!"),

     S("ok?"),
     S("fails?"),
);

struct pass {
    Arena *arena;
    VM    *vm;
    Scope *scope;

    NodeFile *file; // NULL for REPL

    SourceErrors *errs;

    i32 lastFunc;
    i32 lastPipe;
    i32 lastCall;
    i32 lastChild;
};

static inline void errorf(
    struct pass *ctx, SourceRange range, const char *restrict fmt, ...
) {
    va_list ap;
    va_start(ap, fmt);
    struct SourceError *err = MkSourceError(range, fmt, ap);
    va_end(ap);

    APPEND(*ctx->errs, err);
}

static SourceRange fnRange(FuncDef *fn) {
    return (SourceRange){
        .begin = fn->func->base.range.begin,
        .end = fn->func->body.base->range.begin,
    };
}

static SourceRange mkRange(SourceRange begin, SourceRange end) {
    assert(begin.begin <= end.end);
    return (SourceRange){
        .begin = begin.begin,
        .end = end.end,
    };
}

static SourceRange exprRange(NodeExprs exprs) {
    assert(exprs.len > 0);
    return mkRange(IDX(exprs, 0).base->range, LAST(exprs).base->range);
}

static void pass1(struct pass *ctx, NodeStmts stmts, Nodes stack);
static void pass2(struct pass *ctx, NodeStmts stmts, Nodes stack);

void ScopePass(
    Arena *a, VM *vm, Scope *s, SourceErrors *errs, NodeStmts stmts, NodeFile *file
) {
    struct pass ctx = {
        .arena = a,
        .vm = vm,
        .scope = s,
        .file = file,
        .errs = errs,
        .lastFunc = s->funcs.len,
        .lastPipe = s->pipes.len,
        .lastCall = s->calls.len,
        .lastChild = s->childs.len,
    };
    
    if (s->file == NULL) {
        ARENA_NEW(a, FileScope, fs) {};
        s->file = fs;
    }

    Nodes stack = LOCAL(Nodes, 256);
    pass1(&ctx, stmts, stack);
    if (errs->len) {
        return;
    }
    pass2(&ctx, stmts, stack);
}

static void dumpFrame(Frame *f) {
    Printf(
        "    FRAME(%d locals, %d heaps) at %p%s\n",
        f->numLocalVars, f->numHeapVars, f,
        f->refs.len ? S(" and the following refs:") : S("")
    );

    for (i32 i = 0; i < f->refs.len; i++) {
        HeapFrameRef *hfr = f->refs.a[i];
        Printf(
            "        %-7s %v\t%p\n",
            hfr->frame == f ? S("self") : S("ref"),
            MkLocalVarLoc(hfr->index),
            hfr->frame
        );
    }
}

void dumpScope(Scope *s) {
    Printf("Scope %+q at %p:\n", s->name, s);
    if (!s->parent || s->frame != s->parent->frame) {
        dumpFrame(s->frame);
    }

    for (i32 i = 0; i < s->vars.len; i++) {
        VarDef *sv = s->vars.a[i];
        if (sv->type == VTReference) {
            Printf(
                "    $%-10s %v\t\n",
                sv->name, 
                sv->loc
                //sv->heapFrame ? sv->heapFrame->scope->name : S("?")
            );
        } else {
            Printf(
                "    $%-10s %v\n",
                sv->name, 
                sv->loc
            );
        }
    }
    Printf("\n");

    for (i32 i = 0; i < s->childs.len; i++) {
        dumpScope(s->childs.a[i]);
    }
}

/*
 * Variables manipulations
 */
VarDef *ScopeFindLocalVar(Scope *s, Str name) {
    for (i32 i = 0; i < s->vars.len; i++) {
        if (StrEqual(name, s->vars.a[i]->name)) {
            return s->vars.a[i];
        }
    }
    return NULL;
}

VarDef *ScopeFindVar(Scope *s, Str name) {
    if (!s) {
        return NULL;
    }
    VarDef *out = ScopeFindLocalVar(s, name);
    if (out) {
        return out;
    }
    return ScopeFindVar(s->parent, name);
}

// heapFrameRef takes some parent Scope ref and tries to find HeapFrameRef for
// it. It creates one recursively, if it doesn't exist.
static HeapFrameRef *heapFrameRef(Arena *a, Scope *s, Frame *ref) {
    for (i32 i = 0; i < s->frame->refs.len; i++) {
        HeapFrameRef *hfr = IDX(s->frame->refs, i);
        if (hfr->frame == ref) {
            return hfr;
        }
    }

    // Frame wasn't found, let's add it
    assert(a);

    // it doesn't exist, make sure it exist in parent
    if (s->frame != ref) {
        assert(s->parent);
        heapFrameRef(a, s->parent, ref);
    }

    ARENA_NEW(a, HeapFrameRef, tmp) {
        .frame = ref,
        .index = -1,
    };
    APPEND_ARENA(a, s->frame->refs, tmp);
    return tmp;
}

static VarDef *refVar(struct pass *ctx, Scope *scope, VarDef *in) {
    if (!scope) {
        return NULL;
    }

    in->isReferenced = true;
    if (in->ref) {
        in = in->ref;
    }
    
    HeapFrameRef *hfr = heapFrameRef(ctx->arena, scope, in->ref->scope->frame);
    assert(hfr);

    if (in->type == VTLocal) {
        in->type = VTReference;
        in->indexInHeapFrame = in->scope->frame->numHeapVars++;
        in->heapFrame = heapFrameRef(ctx->arena, in->scope, in->scope->frame);
    }

    ARENA_NEW(ctx->arena, VarDef, out) {
        .scope = scope,
        .name = in->name,
        .type = VTReference,
        .index = -1,
        .indexInHeapFrame = in->indexInHeapFrame,
        .heapFrame = hfr,
        .ref = in->ref,
    };
    APPEND_ARENA(ctx->arena, scope->vars, out);
    return out;
}

/*
 * Router manipulations
 */
static FuncRouter *funcRouterFind(FuncRouter *r, Strs names) {
    if (names.len == 0) {
        return r;
    }

    for (i32 i = 0; i < r->childs.len; i++) {
        FuncRouter *child = &r->childs.a[i];
        if (StrEqual(names.a[0], child->name)) {
            return funcRouterFind(child, SUBSLICE(names, 1, names.len));
        }
    }

    // we have found nothing in this node, return NULL, if it's a root node,
    // so that ScopeFindFunc can search the parent
    return r->name.len != 0 ? r : NULL;
}

FuncRouter *ScopeFindFunc(Scope *s, Strs names) {
    assert(names.len);
    if (!s || s->type == STGlobal) {
        return NULL;
    }

    FuncRouter *r = funcRouterFind(&s->root, names);
    if (r) {
        return r;
    }

    return ScopeFindFunc(s->parent, names);
}

static Error cmdRouterAdd(Arena *a, Scope *s, CmdRouter *router, FuncDef *sf) {
    CmdRouter *next;
    for (i32 i = 0; i < sf->names.len; i++, router = next) {
        Str  cur  = IDX(sf->names, i);
        u32  hash = HashStr(cur);
        bool last = i == sf->names.len - 1;
        Str helpName = cur;
        if (i == 0 && StrEqual(cur, S("main")) && s->scriptName.len > 0) {
            helpName = s->scriptName;
        }

        next = NULL;

        Strs name = SUBSLICE(sf->names, 0, i + 1);
        Formatter curName = MkIface(StrsFormatter, &name);

        CmdName *entry = CmdRouterFindNoRec(router, hash, cur);
        if (entry && entry->cmd.tab == &CmdRouterCmd) {
            next = entry->cmd.self;
        } else if (entry) {
            if (last) {
                return Errorf("router", "%v is already defined", curName);
            }

            ARENA_NEW(a, CmdRouter, tmp) {
                .name = helpName,
                .parent = s,
                .default_ = entry->cmd,
            };

            entry->cmd = MkIface(CmdRouterCmd, tmp);
            next = tmp;
        }

        if (next && next->parent != s) {
            return Errorf("router", "'%v' is already defined in another scope", curName);
        }

        if (last) {
            if (!next) {
                CmdRouterAdd(a, router, cur, sf->cmd);
                return NoError;
            }
            if (next->default_.tab) {
                return Errorf("router", "'%s' is already defined", curName);
            }

            next->default_ = sf->cmd;
            return NoError;
        }

        if (!next) {
            ARENA_NEW(a, CmdRouter, tmp) {
                .name = helpName,
                .parent = s,
            };
            next = tmp;
            CmdRouterAdd(a, router, cur, MkIface(CmdRouterCmd, tmp));
        }
    }

    Panicf("not reachable");
}

static void funcRouterAdd(
    struct pass *ctx, FuncRouter *router, Strs names, FuncDef *sf
) {
    if (names.len == 0) {
        if (router->func) {
            errorf(
                ctx, sf->func->header, "function %q is already defined", sf->fullName
            );
            return;
        }
        router->func = sf;
        return;
    }

    Str  head = names.a[0];
    Strs tail = SUBSLICE(names, 1, names.len);

    for (i32 i = 0; i < router->childs.len; i++) {
        FuncRouter *child = &router->childs.a[i];
        if (!StrEqual(child->name, head)) {
            continue;
        }

        funcRouterAdd(ctx, child, tail, sf);
        return;
    }

    FuncRouter child = {
        .name = head,
        .names = SUBSLICE(sf->names, 0, sf->names.len - names.len + 1),
    };
    APPEND_ARENA(ctx->arena, router->childs, child);
    funcRouterAdd(ctx, &LAST(router->childs), tail, sf);
}

/*
 * Pass 1 node implementations
 */
static bool pass1Usage(void *arg, Node n, Nodes stack);
static bool pass1Declaration(void *arg, Node n, Nodes stack);

static bool strJoinable(NodeExpr expr) {
    if (expr.type != NStr) {
        return false;
    }
    return !(StrEqual(expr.str->str, S("*")) || StrEqual(expr.str->str, S("~")));
}

static void quotedStr(struct pass *ctx, NodeQuotedStr *qs, Nodes stack) {
    i32 j = 0;
    for (i32 i = 0; i < qs->parts.len; i++) {
        NodeExpr cur = qs->parts.a[i];
        NodeWalkContinue(cur._node, stack, pass1Usage, ctx);

        NodeExpr prev = j > 0 ? qs->parts.a[j - 1] : (NodeExpr){};
        if (strJoinable(cur) && strJoinable(prev)) {
            prev.str->str = StrAppend(ctx->arena, prev.str->str, cur.str->str);
        } else {
            qs->parts.a[j++] = cur;
        }
    }
    qs->parts.len = j;
}

static void word(struct pass *ctx, NodeWord *w, Nodes stack) {
    i32 j = 0;
    for (i32 i = 0; i < w->exprs.len; i++) {
        NodeExpr cur = w->exprs.a[i];
        NodeWalkContinue(cur._node, stack, pass1Usage, ctx);

        NodeExpr prev = j > 0 ? w->exprs.a[j - 1] : (NodeExpr){};
        if (strJoinable(cur) && strJoinable(prev)) {
            prev.str->str = StrAppend(ctx->arena, prev.str->str, cur.str->str);
        } else {
            w->exprs.a[j++] = cur;
        }
    }
    w->exprs.len = j;
}

static void numInt(NodeNum *n, struct pass *ctx) {
    Str str = n->src;
    ValueIntFmt fmt = {};

    if (StrHasPrefix(str, S("-"))) {
        str = SUBSLICE(str, 1, str.len);
    } else if (StrHasPrefix(str, S("+"))) {
        str = SUBSLICE(str, 1, str.len);
        fmt.plus = true;
    }

    if (StrHasPrefix(str, S("0x"))) {
        fmt.base = VIFHex;
        if (StrIndexAny(str, S("ABCDEF")) != -1) {
            fmt.base = VIFHEX;
        }
        fmt.prefixZeroes = 1;
    } else if (StrHasPrefix(str, S("0b"))) {
        fmt.base = VIFBinary;
        fmt.prefixZeroes = 1;
    } else if (StrHasPrefix(str, S("0o"))) {
        fmt.base = VIFOctal;
        fmt.prefixZeroes = 1;
    }
    
    if (fmt.base != VIFDecimal) {
        str = SUBSLICE(str, 2, str.len);
    }

    for (i32 i = 0; i < str.len-1; i++) {
        if (IDX(str, i) == '0') {
            fmt.prefixZeroes++;
            assert(fmt.prefixZeroes > 0);
        } else if (IDX(str, i) == '_') {
            // nop
        } else {
            break;
        }
    }

    ARENA_NEW(ctx->arena, Value, num) MkInt(n->whole);
    num->_int.fmt = fmt;
    n->base.interp = MkSIface(ValueTI, num);
}

static void numFloat(NodeNum *n, struct pass *ctx) {
    Str str = n->src;
    ValueFloatFmt fmt = {};

    if (StrHasPrefix(str, S("-"))) {
        str = SUBSLICE(str, 1, str.len);
    } else if (StrHasPrefix(str, S("+"))) {
        str = SUBSLICE(str, 1, str.len);
        fmt.plus = true;
    }

    for (i32 i = 0; i < str.len-1; i++) {
        if (IDX(str, i) == '0') {
            fmt.prefixZeroes++;
            assert(fmt.prefixZeroes > 0);
        } else if (IDX(str, i) == '_') {
            // nop
        } else {
            break;
        }
    }
    for (i32 i = str.len - 1; i > 0; i--) {
        if (IDX(str, i) == '0') {
            fmt.suffixZeroes++;
            assert(fmt.suffixZeroes > 0);
        } else if (IDX(str, i) == '_') {
            // nop
        } else {
            break;
        }
    }
    
    ARENA_NEW(ctx->arena, Value, num) MkFloat(n->whole + n->frac);
    num->_float.fmt = fmt;
    n->base.interp = MkSIface(ValueTI, num);
}

static bool optIsBool(NodeExpr expr) {
    if (expr.type == NExpand) {
        expr = expr.expand->expr;
    }
    if (expr.type != NConvert) {
        return false;
    }
    return StrEqual(expr.convert->fmt, S("bool"));
}

static ArgDst argDst(struct pass *ctx, NodeExpr e) {
    ArgDst out = {};
    if (e.type == NExpand) {
        e = e.expand->expr;
    }
    if (e.type == NConvert) {
        out.fmt = e.convert->fmt;
        e = e.convert->body;
    }
    if (e.type != NVar) {
        Panicf("argDst: not implemented: %+#1v", MkIface(NodeTI, &e._node));
    }
    VarDef *sv = ScopeFindLocalVar(ctx->scope, e.var->name); 
    assert(sv);

    out.name = APrintf(ctx->arena, "$%s", e.var->name),
    out.varLoc = sv->loc;
    assert(out.varLoc.tab);

    return out;
}

static bool isDuplicateOption(OptKVs list, Str name) {
    for (i32 i = 0; i < list.len; i++) {
        if (StrEqual(list.a[i].name, name)) {
            return true;
        }
    }
    return false;
}

static void option(
    NodeOpt *opt, struct pass *ctx, OptKVs *shortOpts, OptKVs *longOpts, Nodes stack
) {
    NodeWalkContinue(opt->var._node, stack, pass1Declaration, ctx);

    ArgDst dst = argDst(ctx, opt->var);
    dst.summary = CommentSummary(opt->doc);
    bool isBool = optIsBool(opt->var);
    bool append = opt->var.type == NExpand;

    for (i32 i = 0; i < opt->keys.len; i++) {
        Str key = IDX(opt->keys, i);
        if (StrHasPrefix(key, S("--"))) {
            Str name = SHIFT(key, S("--").len);
            if (isDuplicateOption(*longOpts, name)) {
                errorf(ctx, opt->base.range, "duplicate option --%s", name);
            }
            APPEND_ARENA(ctx->arena, *longOpts, (OptKV){
                .name = name,
                .dst = dst,
                .isBool = isBool,
                .append = append,
            });
        } else {
            assert(StrHasPrefix(key, S("-")));

            Str name = SHIFT(key, S("-").len);
            if (isDuplicateOption(*shortOpts, name)) {
                errorf(ctx, opt->base.range, "duplicate option -%s", name);
            }
            APPEND_ARENA(ctx->arena, *shortOpts, (OptKV){
                .name = name,
                .dst = dst,
                .isBool = isBool,
                .append = append,
            });
        }
    }
}

static void arguments(
    NodeArgGroup *in, struct pass *ctx,
    ArgDsts *head, ArgDsts *optional, ArgDst **elipsis,
    Nodes stack
) {
    bool elipsisAlreadyFound = false;
    for (i32 j = 0; j < in->args.len; j++) {
        NodeArg *arg = in->args.a[j];
        NodeWalkContinue(NodeArgToNode(arg), stack, pass1Declaration, ctx);

        NodeExpr dst = arg->var;
        if (dst.type == NConvert) {
            dst = dst.convert->body;
        }

        ArgDst argument = argDst(ctx, arg->var);
        argument.summary = CommentSummary(arg->doc);
        if (dst.type == NExpand) {
            if (elipsisAlreadyFound) {
                errorf(
                    ctx, arg->base.range,
                    "can't have two arguments with elipsis in the same group"
                );
            }
            ARENA_NEW(ctx->arena, ArgDst, result) argument;
            *elipsis = result;
            elipsisAlreadyFound = true;
        } else if (!elipsisAlreadyFound) {
            if (arg->optional) {
                APPEND_ARENA(ctx->arena, *optional, argument);
            } else {
                if (optional->len > 0) {
                    errorf(ctx, dst.base->range, "required argument must be optional");
                }
                APPEND_ARENA(ctx->arena, *head, argument);
            }
        } else {
            errorf(
                ctx, arg->base.range,
                "elipsis argument should be the last one in the group"
            );
        }
    }
}

static void func(struct pass *ctx, NodeFunc *f, Nodes stack) {
    Str fullName = StrJoin(ctx->arena, f->names, S(" "));
    ARENA_NEW(ctx->arena, FuncDef, def) {
        .fullName = fullName,
        .names = f->names,
        .scope = {
            .name = APrintf(ctx->arena, "%s::%s", ctx->scope->name, fullName),
            .funcName = fullName,
            .type = STFunc,
            .parent = ctx->scope,
            .file = ctx->scope->file,
            .router.default_ = MkIface(CmdRouterCmd, &ctx->scope->router),
        },
        .func = f,
    };

    if (stack.len > 1) {
        i32 top = stack.len - 2;
        if (IDX(stack, top).type == NBlock) {
            top--;
        }

        if (top > 0 && IDX(stack, top).type != NFunc && IDX(stack, top).type != NFile) {
            errorf(ctx, f->header, "invalid place to define a function");
        }
    }


    f->base.semantic = MkSIface(FuncDefTI, def);

    def->scope.frame = &def->frame;

    APPEND_ARENA(ctx->arena, ctx->scope->funcs, def);
    funcRouterAdd(ctx, &ctx->scope->root, f->names, def);

    struct pass funcCtx = *ctx;
    funcCtx.scope = &def->scope;
    for (i32 i = 0; i < def->func->opts.len; i++) {
        NodeWalkContinue(def->func->opts.a[i]->var._node, stack, pass1Declaration, &funcCtx);
    }
    for (i32 g = 0; g < def->func->groups.len; g++) {
        NodeArgGroup *group = def->func->groups.a[g];
        for (i32 a = 0; a < group->args.len; a++) {
            NodeWalkContinue(NodeArgToNode(group->args.a[a]), stack, pass1Declaration, &funcCtx);
        }
    }
}

static Scope *pipeOriginScope(Scope *s) {
    if (s->type != STPipe) {
        return s;
    }
    return pipeOriginScope(s->parent);
}

static void pipe_(NodeBinCmd *p, struct pass *ctx, Nodes stack) {
    Scope *parent = pipeOriginScope(ctx->scope);
    ARENA_NEW(ctx->arena, PipeInstance, pipe) {
        .scope = {
            .type = STPipe,
            .name = APrintf(
                ctx->arena, "%s|#%d", parent->name, parent->pipes.len
            ),
            .funcName = ctx->scope->funcName,
            .parent = ctx->scope,
            .file = ctx->scope->file,
            .router.default_ = MkIface(CmdRouterCmd, &ctx->scope->router),
        },
        .pipe = p,
    };
    pipe->scope.frame = &pipe->frame;

    APPEND_ARENA(ctx->arena, parent->pipes, pipe);

    struct pass pipeCtx = *ctx;
    pipeCtx.scope = &pipe->scope;

    NodeWalkContinue(p->left._node, stack,  pass1Usage, &pipeCtx);
    NodeWalkContinue(p->right._node, stack, pass1Usage, ctx);
}

static bool varPredefined(NodeVar *var, struct pass *ctx) {
    if (StrEqual(var->name, S("env"))) {
        var->base.interp = MkEnvVarLoc();
        return true;
    }

    if (StrEqual(var->name, S("cookie"))) {
        if (!ctx->scope->file->cookieAllocated) {
            ctx->scope->file->cookie = ctx->vm->global->cookies++;
            ctx->scope->file->cookieAllocated = true;
        }
        var->base.interp = MkCookieVarLoc(ctx->scope->file->cookie);
        return true;
    }

    return false;
}

static void varUsage(NodeVar *var, struct pass *ctx) {
    if (varPredefined(var, ctx)) {
        return;
    }

    VarDef *sv = ScopeFindVar(ctx->scope, var->name);
    if (!sv) {
        errorf(
            ctx, var->base.range,
            "$%s is used but not declared, use ':=' to declare a new variable",
            var->name
        );
        return;
    }

    if (sv->scope->frame == ctx->scope->frame) {
        // all good
    } else if (sv->type == VTGlobal) {
        ARENA_NEW(ctx->arena, VarDef, tmp) {
            .scope = ctx->scope,
            .name  = var->name,
            .type  = VTGlobal,
            .index = sv->index,
            .loc   = sv->loc,
            .ref   = sv->ref,
        };
        APPEND_ARENA(ctx->arena, ctx->scope->vars, tmp);
        APPEND_ARENA(ctx->arena, ctx->scope->frame->vars, tmp);
        sv = tmp;
    } else if (ctx->scope->type == STPipe || ctx->scope->type == STFunc) {
        sv = refVar(ctx, ctx->scope, sv);
        if (!sv) {
            errorf(
                ctx, var->base.range,
                "$%s can't be referenced from this context",
                var->name
            );
            return;
        }
    } else {
        NOT_IMPLEMENTED();
    }
    var->base.semantic = MkSIface(VarDefTI, sv);
}

static void varDeclaration(NodeVar *var, struct pass *ctx) {
    if (varPredefined(var, ctx)) {
        return;
    }

    VarDef *sv = ScopeFindLocalVar(ctx->scope, var->name);
    if (sv) {
        var->base.semantic = MkSIface(VarDefTI, sv);
        return;
    }

    Scope *pipeOrigin = pipeOriginScope(ctx->scope);
    if (ctx->scope->type == STPipe) {
        ARENA_NEW(ctx->arena, VarDef, tmp) {
            .scope = pipeOrigin,
            .name  = var->name,
            .type  = pipeOrigin->type == STGlobal ? VTGlobal : VTLocal,
            .index = -1, 
            .ref = tmp,
        };
        if (pipeOrigin->type == STGlobal) {
            tmp->index = pipeOrigin->frame->numLocalVars++;
            tmp->loc = MkGlobalVarLoc(tmp->index);
        }
        APPEND_ARENA(ctx->arena, pipeOrigin->vars, tmp);
        sv = tmp;

        if (pipeOrigin->type == STGlobal) {
            ARENA_NEW(ctx->arena, VarDef, tmp) {
                .scope = ctx->scope,
                .name  = var->name,
                .type  = VTGlobal,
                .index = sv->index,
                .loc   = sv->loc,
                .ref   = sv,
            };
            APPEND_ARENA(ctx->arena, ctx->scope->vars, tmp);
            APPEND_ARENA(ctx->arena, ctx->scope->frame->vars, tmp);
        } else {
            VarDef *ref = refVar(ctx, ctx->scope, sv);
            assert(ref);
        }
    } else {
        ARENA_NEW(ctx->arena, VarDef, tmp) {
            .scope = ctx->scope,
            .name  = var->name,
            .type  = ctx->scope->type == STGlobal ? VTGlobal : VTLocal,
            .index = -1, 
        };
        if (ctx->scope->type == STGlobal) {
            tmp->index = ctx->scope->frame->numLocalVars++;
            tmp->loc = MkGlobalVarLoc(tmp->index);
        }
        tmp->ref = tmp;
        APPEND_ARENA(ctx->arena, ctx->scope->vars, tmp);
        APPEND_ARENA(ctx->arena, ctx->scope->frame->vars, tmp);
        sv = tmp;
    }
    var->base.semantic = MkSIface(VarDefTI, sv);
}

static void pass1NewScope(Node n, struct pass *ctx, Nodes stack) {
    ARENA_NEW(ctx->arena, Scope, s) {
        .type = ctx->scope->type,
        .name = APrintf(ctx->arena, "%s~%s", ctx->scope->name, NodeNames[n.type]),
        .funcName = ctx->scope->funcName,
        .parent = ctx->scope,
        .file = ctx->scope->file,
        .frame = ctx->scope->frame,
        .router.default_ = MkIface(CmdRouterCmd, &ctx->scope->router),
    };

    APPEND_ARENA(ctx->arena, ctx->scope->childs, s);

    struct pass scopeCtx = *ctx;
    scopeCtx.scope = s;

    switch (n.type) {
    default:
        Panicf("%s can't create a new scope", NodeNames[n.type]);

    case NBlock:
        for (i32 i = 0; i < n.block->stmts.len; i++) {
            NodeWalkContinue(n.block->stmts.a[i]._node, stack, pass1Usage, &scopeCtx);
        }
        break;

    case NIf:
        NodeWalkContinue(n.if_->cond._node, stack, pass1Usage, &scopeCtx);
        NodeWalkContinue(n.if_->then._node, stack, pass1Usage, &scopeCtx);
        NodeWalkContinue(n.if_->otherwise._node, stack, pass1Usage, &scopeCtx);
        break;

    case NFor:
        if (n.for_->iterator.type == NNull && n.for_->vars[1].type != NNull) {
            errorf(ctx, n.for_->vars[1].base->range,
                "for-over-stream loop can only have a single variable");
        }
        NodeWalkContinue(n.for_->vars[0]._node, stack, pass1Declaration, &scopeCtx);
        NodeWalkContinue(n.for_->vars[1]._node, stack, pass1Declaration, &scopeCtx);
        NodeWalkContinue(n.for_->iterator._node, stack, pass1Usage, &scopeCtx);
        NodeWalkContinue(n.for_->chain._node, stack, pass1Usage, &scopeCtx);
        break;
    }
}


static void selector(
    NodeSel *sel, bool passDecls(void *, Node, Nodes), struct pass *ctx, Nodes stack
) {
    NodeWalkContinue(sel->expr._node, stack, passDecls, ctx);
    for (i32 i = 0; i < sel->sels.len; i++) {
        NodeWalkContinue(sel->sels.a[i]._node, stack, pass1Usage, ctx);
    }
    if (!sel->base.interp.tab) {
        ARENA_NEW(ctx->arena, SelCache, cache) {};
        for (i32 i = 0; i < sel->sels.len; i++) {
            NodeSelector s = sel->sels.a[i];
            if (s.type == NIndex) {
                APPEND_ARENA(ctx->arena, cache->indexes, i);
            } else if (s.type == NSlice) {
                APPEND_ARENA(ctx->arena, cache->indexes, i);
                APPEND_ARENA(ctx->arena, cache->indexes, i);
            } else if (s.type == NColon) {
                APPEND_ARENA(ctx->arena, cache->colons, i);
            } else if (s.type == NAppend) {
                if (i + 1 != sel->sels.len) {
                    errorf(
                        ctx, s.append->base.range,
                        "Append '[]' should be the last operator in the accessor"
                    );
                }
            }
        }
        sel->base.interp = MkSIface(SelCacheTI, cache);
    }
}

static bool pass1Usage(void *arg, Node n, Nodes stack) {
    struct pass *ctx = arg;

    switch (n.type) {
    default:
        return false;

    case NIf:
    case NBlock:
    case NFor:
        pass1NewScope(n, ctx, stack);
        return true;

    case NAssign: {
        AssignExpands *expands = NULL;
        if (!n.assign->base.interp.tab) {
            ARENA_NEW(ctx->arena, AssignExpands, tmp) {};
            expands = tmp;
            n.assign->base.interp = MkSIface(AssignExpandsTI, expands);
        }

        auto declOrUse = n.assign->isDeclare ? pass1Declaration : pass1Usage;
        i32 varsCount = ctx->scope->vars.len;
        for (i32 i = 0; i < n.assign->left.len; i++) {
            NodeExpr left = n.assign->left.a[i];
            if (left.type == NExpand) {
                if (expands) {
                    APPEND_ARENA(ctx->arena, expands->left, i);
                }
                NodeWalkContinue(left.expand->expr._node, stack, declOrUse, arg);
            } else {
                NodeWalkContinue(left._node, stack, declOrUse, arg);
            }
        }
        if (n.assign->isDeclare && varsCount == ctx->scope->vars.len) {
            errorf(
                ctx, n.base->range,
                "no new variables defined, maybe use '=' instead of ':='"
            );
        }

        if (n.assign->rightCmd.type) {
            if (expands) {
                APPEND_ARENA(ctx->arena, expands->right, 0);
            }
            NodeWalkContinue(n.assign->rightCmd._node, stack, pass1Usage, arg);
        } else for (i32 i = 0; i < n.assign->right.len; i++) {
            NodeExpr right = n.assign->right.a[i];
            if (right.type == NExpand) {
                if (expands) {
                    APPEND_ARENA(ctx->arena, expands->right, i);
                }
                NodeWalkContinue(right.expand->expr._node, stack, pass1Usage, arg);
            } else {
                NodeWalkContinue(right._node, stack, pass1Usage, arg);
            }
        }
        return true;
    }

    case NNum:
        if (n.num->fp) {
            numFloat(n.num, ctx);
        } else {
            numInt(n.num, ctx);
        }
        return true;

    case NWord:
        word(ctx, n.word, stack);
        return true;

    case NQuotedStr:
        quotedStr(ctx, n.quotedStr, stack);
        return true;

    case NFunc:
        func(ctx, n.func, stack);
        return true;

    case NExec: {
        Strs args = NodeExprsAsStrs(ctx->arena, n.exec->words);
        ARENA_NEW(ctx->arena, FuncCall, sc) {
            .exec = n.exec,
            .modifier = RMRun,
        };
        n.exec->base.semantic = MkSIface(FuncCallTI, sc);

        Str first = {};
        if (args.len > 0) {
            first = args.a[0];
        }

        bool hasModifier = false;
        if (StrEqual(first, S("defer"))) {
            sc->modifier = RMDefer;
            hasModifier = true;
        } else if (StrEqual(first, S("wrap"))) {
            sc->modifier = RMWrap;
            hasModifier = true;
        } else if (StrEqual(first, S("run"))) {
            sc->modifier = RMRun;
            hasModifier = true;
        }
        if (hasModifier) {
            args = SUBSLICE(args, 1, args.len);
        }

        i32 modLen = 0;
        for (; modLen < args.len; modLen++) {
            if (StrsIndex(SyModifiers, args.a[modLen]) < 0) {
                break;
            }
        }

        sc->modArgs = SUBSLICE(args, 0, modLen);
        sc->plainArgs = SUBSLICE(args, modLen, args.len);
        sc->args = SUBSLICE(
            n.exec->words,
            (hasModifier ? 1 : 0) + modLen,
            n.exec->words.len
        );

        APPEND_ARENA(ctx->arena, ctx->scope->calls, sc);
        return false;
    }

    case NBinCmd:
        if (n.binCmd->op == COPipe) {
            pipe_(n.binCmd, arg, stack);
            return true;
        }
        return false;
    case NSel:
        selector(n.sel, pass1Usage, ctx, stack);
        return true;
    case NVar:
        varUsage(n.var, ctx);
        return true;
    }
}

static bool pass1Declaration(void *arg, Node n, Nodes stack) {
    struct pass *ctx = arg;

    switch (n.type) {
    default:
        return false;

    case NSel:
        selector(n.sel, pass1Declaration, ctx, stack);
        return true;
    
    case NVar:
        varDeclaration(n.var, ctx);
        return true;
    }
}

void pass1VisitAllFuncs(struct pass *ctx, Scope *s, FuncRouter *r) {
    FuncDef *sf = r->func;
    if (sf) for (i32 j = 0; j < sf->frame.refs.len; j++) {
        Frame *ref = sf->frame.refs.a[j]->frame;
        if (ref == &sf->frame) {
            continue;
        }
        heapFrameRef(ctx->arena, s, ref);
    }

    for (i32 j = 0; j < r->childs.len; j++) {
        pass1VisitAllFuncs(ctx, s, &r->childs.a[j]);
    }
}

void pass1ScopeA(struct pass *ctx, Scope *s, Nodes stack) {
    i32 isGlobal = s->parent == NULL;
    for (i32 i = isGlobal*ctx->lastFunc; i < s->funcs.len; i++) {
        FuncDef *def = s->funcs.a[i];
        assert(def->func->body.type == NBlock);

        struct pass funcCtx = *ctx;
        funcCtx.scope = &def->scope;
        pass1(&funcCtx, def->func->body.block->stmts, stack);
    }

    for (i32 i = isGlobal*ctx->lastPipe; i < s->pipes.len; i++) {
        PipeInstance *sp = s->pipes.a[i];

        struct pass pipeCtx = *ctx;
        pipeCtx.scope = &sp->scope;
        pass1(&pipeCtx, (NodeStmts){}, stack);
    }

    for (i32 i = isGlobal*ctx->lastCall; i < s->calls.len; i++) {
        FuncCall *sc = s->calls.a[i];
        if (sc->plainArgs.len == 0) {
            continue;
        }
        FuncRouter *sr = ScopeFindFunc(s, sc->plainArgs);
        if (sr) {
            if (sr->names.len < sc->plainArgs.len && sr->func == NULL) {
                errorf(
                    ctx, exprRange(SUBSLICE(sc->args, 0, sr->names.len + 1)),
                    "%v doesn't have sub-command %q",
                    MkIface(StrsFormatter, &sr->names),
                    IDX(sc->plainArgs, sr->names.len)
                );
                continue;
            }
            pass1VisitAllFuncs(ctx, s, sr);
            sc->router = sr;
        } 
    }

    for (i32 i = isGlobal*ctx->lastChild; i < s->childs.len; i++) {
        pass1ScopeA(ctx, s->childs.a[i], stack);
    }
}

void pass1ScopeB(struct pass *ctx, Scope *s, Nodes stack) {
    for (i32 i = 0; i < s->frame->vars.len; i++) {
        VarDef *sv = s->frame->vars.a[i];
        if (sv->index != -1) {
            continue;
        }

        switch (sv->type) {
        case VTGlobal:
            Panicf("pass: global variables should be allocated upon discovery");
            break;
        case VTLocal:
            sv->index = s->frame->numLocalVars++;
            sv->loc = MkLocalVarLoc(sv->index);
            break;
        case VTReference:
            assert(sv->indexInHeapFrame != -1); // set by refVar
            sv->index = sv->heapFrame->index;
            sv->loc = MkHeapVarLoc(sv->index, sv->indexInHeapFrame);
            break;
        }
    }

    for (i32 i = 0; i < s->vars.len; i++) {
        VarDef *sv = s->vars.a[i];
        if (sv->index != -1 || sv->type != VTReference) {
            continue;
        }

        assert(sv->indexInHeapFrame != -1); // set by refVar
        sv->index = sv->heapFrame->index;
        sv->loc = MkHeapVarLoc(sv->index, sv->indexInHeapFrame);
    }

    i32 startFunc = s->type == STGlobal ? ctx->lastFunc : 0;
    for (i32 i = startFunc; i < s->funcs.len; i++) {
        FuncDef *sf = s->funcs.a[i];
        NodeFunc *f = sf->func;

        struct pass funcCtx = *ctx;
        funcCtx.scope = &sf->scope;

        OptKVs shortOpts = {}, longOpts = {};
        for (i32 i = 0; i < f->opts.len; i++) {
            option(f->opts.a[i], &funcCtx, &shortOpts, &longOpts, stack);
        }

        ARENA_NEW(ctx->arena, OptMapper, opt) {
            .name = sf->fullName,
            .frame.stackSize = sf->frame.numLocalVars,
            .frame.heapSize = sf->frame.numHeapVars,
            .shortOpts = shortOpts,
            .longOpts = longOpts,
            .chain.cmd = MkIface(NodeCmdCmd, &sf->func->body),
        };
        arguments(
            f->groups.a[0], &funcCtx,
            &opt->chain.head, &opt->chain.optional, &opt->chain.elipsis,
            stack
        );
        ARENA_NEW(ctx->arena, FuncHelp, funcHelp) {
            .name = sf->fullName,
            .func = sf->func,
        };

        bool isMain = StrEqual(sf->fullName, S("main"))
            || StrHasPrefix(sf->fullName, S("main "));
        if (isMain && s->scriptName.len > 0)
        {
            Str name = APrintf(
                ctx->arena,
                "%s%s",
                s->scriptName,
                SHIFT(sf->fullName, S("main").len)
            );
            opt->name = name;
            funcHelp->name = name;
        }
        if (f->doc && f->doc->text.len > 0) {
            opt->summary = IDX(f->doc->text, 0);
            if (f->doc->text.len > 1) {
                opt->description = MkIface(FuncDescriptionDoc, funcHelp);
            }
        }
        opt->synopsis = MkIface(FuncSynopsisDoc, funcHelp);
        if (shortOpts.len + longOpts.len > 0) {
            opt->options = MkIface(FuncOptionsDoc, funcHelp);
        }
        sf->om = opt;

        if (ctx->scope->type == STGlobal) {
            sf->cmd = MkIface(OptMapperCmd, opt);

            Error err = cmdRouterAdd(ctx->arena, ctx->scope, &ctx->scope->router, sf);
            if (err.tab) {
                errorf(ctx, fnRange(sf), "%w", err);
                FREE(err);
            }
            err = cmdRouterAdd(ctx->arena, ctx->scope, &ctx->scope->export, sf);
            if (err.tab) {
                errorf(ctx, fnRange(sf), "%w", err);
                FREE(err);
            }
        }
    }
    for (i32 i = 0; i < s->childs.len; i++) {
        pass1ScopeB(ctx, s->childs.a[i], stack);
    }
}

void pass1(struct pass *ctx, NodeStmts stmts, Nodes stack) {
    Scope *s = ctx->scope;

    for (i32 i = 0; i < stmts.len; i++) {
        NodeWalkContinue(stmts.a[i]._node, stack, pass1Usage, ctx);
    }

    pass1ScopeA(ctx, s, stack);

    // always allocate own heap variables in Local(0)
    for (i32 i = 0; i < s->frame->refs.len; i++) {
        HeapFrameRef *hfr = s->frame->refs.a[i];
        assert(hfr->index == -1);
        if (hfr->frame == s->frame) {
            assert(s->frame->numLocalVars == 0);
            s->frame->refs.a[i] = s->frame->refs.a[0];
            s->frame->refs.a[0] = hfr;
            break;
        }
    }
    for (i32 i = 0; i < s->frame->refs.len; i++) {
        HeapFrameRef *hfr = s->frame->refs.a[i];
        assert(hfr->index == -1);
        if (hfr->index == -1) {
            hfr->index = s->frame->numLocalVars++;
        }
    }

    if (ctx->scope == STGlobal) {
        assert(ctx->scope->frame->refs.len == 0);
    }

    pass1ScopeB(ctx, s, stack);

    //dumpScope(ctx->scope);
}

/*
 * Pass 2
 */

#include "builtin/builtin.h"

static void pass2Call(struct pass *ctx, FuncCall *sc, Nodes stack);
static bool pass2Visiter(void *arg, Node n, Nodes stack);
static Error cmdRouterAdd(Arena *a, Scope *s, CmdRouter *router, FuncDef *sf);
static PipeRunner *mkPipeRunner(struct pass *ctx, PipeInstance *sp);

static PipeRunner *mkPipeRunner(struct pass *ctx, PipeInstance *sp) {
    Scope *s = &sp->scope;
    assert(s->parent->type == STGlobal || s->frame->numLocalVars == s->frame->refs.len);

    ARENA_NEW(ctx->arena, PipeRunner, out) {
        .copyStack = ARENA_MAKE_SLICE(
            ctx->arena, i32s, s->frame->refs.len, s->frame->refs.len
        ),
        .body = sp->pipe->left,
    };

    for (i32 i = 0; i < s->frame->refs.len; i++) {
        Frame *ref = s->frame->refs.a[i]->frame;
        HeapFrameRef *hfr = heapFrameRef(NULL, ctx->scope, ref);
        IDX(out->copyStack, i) = hfr->index;
    }

    return out;
}

static Cmd modifyCmd(Arena *a, Strs mods, Cmd cmd) {
    if (mods.len == 0) {
        return cmd;
    }

    Str head = mods.a[0];
    Strs tail = SUBSLICE(mods, 1, mods.len);
    cmd = modifyCmd(a, tail, cmd);

    if (StrEqual(head, S("help"))) {
        ARENA_NEW(a, HelpMod, out) { cmd };
        return MkIface(HelpModCmd, out);
    }
    if (StrEqual(head, S("ignore!"))) {
        ARENA_NEW(a, IgnoreMod, out) { cmd };
        return MkIface(IgnoreModCmd, out);
    }
    if (StrEqual(head, S("merge!"))) {
        ARENA_NEW(a, MergeMod, out) { cmd };
        return MkIface(MergeModCmd, out);
    }
    if (StrEqual(head, S("mute!"))) {
        ARENA_NEW(a, MuteMod, out) { cmd };
        return MkIface(MuteModCmd, out);
    }
    if (StrEqual(head, S("noerr!"))) {
        ARENA_NEW(a, NoErrMod, out) { cmd };
        return MkIface(NoErrModCmd, out);
    }
    if (StrEqual(head, S("noout!"))) {
        ARENA_NEW(a, NoOutMod, out) { cmd };
        return MkIface(NoOutModCmd, out);
    }
    if (StrEqual(head, S("time!"))) {
        ARENA_NEW(a, TimeMod, out) { cmd };
        return MkIface(TimeModCmd, out);
    }
    if (StrEqual(head, S("try!"))) {
        ARENA_NEW(a, TryMod, out) { cmd };
        return MkIface(TryModCmd, out);
    }
    if (StrEqual(head, S("ok?"))) {
        ARENA_NEW(a, OKMod, out) { cmd };
        return MkIface(OKModCmd, out);
    }
    if (StrEqual(head, S("fails?"))) {
        ARENA_NEW(a, FailsMod, out) { cmd };
        return MkIface(FailsModCmd, out);
    }

    Panicf("unknown modifier %q", head);
}

// funcRouterGetAFunc returns first found function inside the given FuncRouter
static FuncDef *funcRouterGetAFunc(FuncRouter *fr) {
    if (fr->func) {
        return fr->func;
    }

    for (i32 i = 0; i < fr->childs.len; i++) {
        FuncDef *fd = funcRouterGetAFunc(&fr->childs.a[i]);
        if (fd) {
            return fd;
        }
    }

    Panicf("not reachable");
}

static i32s mkHeapFrameMap(Arena *a, Scope *scope, HeapFrameRefs refs, Frame *self) {
    i32s map = ARENA_MAKE_SLICE(a, i32s, refs.len, refs.len);
    for (i32 i = 0; i < refs.len; i++) {
        Frame *ref = refs.a[i]->frame;
        i32 to = refs.a[i]->index;
        assert(to >= 0);
        if (ref == self) {
            map.a[to] = -1;
            continue;
        }

        HeapFrameRef *hfr = heapFrameRef(NULL, scope, ref);
        assert(hfr);
        assert(hfr->index >= 0);
        map.a[to] = hfr->index;
    }
    return map;
}

static ClosRunner *mkClosureRunner(Arena *a, Scope *scope, FuncCall *fc, FuncDef *fd) {
    SourceRange range = {
        IDX(fc->args, 0).base->range.begin,
        LAST(fc->args).base->range.end,
    };

    i32 elipsis = 0;
    for (i32 i = fd->names.len; i < fc->args.len; i++) {
        NodeExpr expr = IDX(fc->args, i);
        if (expr.type == NExpand) {
            elipsis++;
        }
    }

    ARENA_NEW(a, ClosRunner, out) {
        .modifier = fc->modifier,
        .elipsis = elipsis,
        .exprs = SUBSLICE(fc->args, fd->names.len, fc->args.len),
        .frame = { fd->frame.numLocalVars, fd->frame.numHeapVars },
        .map = mkHeapFrameMap(a, scope, fd->frame.refs, &fd->frame),
        .cmd = modifyCmd(a, fc->modArgs, MkIface(OptMapperClosureCmd, fd->om)),
        .location = MkSourceRange(range),
    };

    return out;
}

static Cmd mkInnerClosureCmd(Arena *a, Scope *s, FuncCall *fc, FuncDef *fd) {
    ARENA_NEW(a, FrameMapper, mapper) {
        .frame = { fd->frame.numLocalVars, fd->frame.numHeapVars },
        .map = mkHeapFrameMap(a, s, fd->frame.refs, &fd->frame),
        .cmd = modifyCmd(a, fc->modArgs, MkIface(OptMapperClosureCmd, fd->om)),
    };
    return MkIface(FrameMapperCmd, mapper);
}

static Cmd mkInnerClosureRouterCmd(Arena *a, Scope *s, FuncCall *fc, FuncRouter *fr) {
    if (fr->childs.len == 0) {
        return mkInnerClosureCmd(a, s, fc, fr->func);
    }

    ARENA_NEW(a, CmdRouter, router) {
        .name = fr->name,
        .parent = &funcRouterGetAFunc(fr)->scope.parent,
        .cmds = ARENA_MAKE_SLICE(a, CmdNames, 0, fr->childs.len),
        .hashes = ARENA_MAKE_SLICE(a, u32s, 0, fr->childs.len),
        .default_ = fr->func ? mkInnerClosureCmd(a, s, fc, fr->func) : (Cmd){},
    };
    for (i32 i = 0; i < fr->childs.len; i++) {
        FuncRouter *child = &fr->childs.a[i];
        CmdRouterAdd(
            a, router, child->name, mkInnerClosureRouterCmd(a, s, fc, child)
        );
    }
    return MkIface(CmdRouterCmd, router);
}

static Interface callClosureRouter(struct pass *ctx, FuncCall *fc, FuncRouter *fr) {
    if (fr->childs.len == 0) {
        ClosRunner *cr = mkClosureRunner(ctx->arena, ctx->scope, fc, fr->func);
        return MkSIface(ClosRunnerTI, cr);
    }

    SourceRange range = {
        IDX(fc->args, 0).base->range.begin,
        LAST(fc->args).base->range.end,
    };
    i32 elipsis = 0;
    for (i32 i = 0; i < fc->args.len; i++) {
        NodeExpr expr = IDX(fc->args, i);
        if (expr.type == NExpand) {
            elipsis++;
        }
    }

    if (fc->modifier == RMRun) {
        Cmd router = mkInnerClosureRouterCmd(ctx->arena, ctx->scope, fc, fr);
        ARENA_NEW(ctx->arena, CmdRunner, cr) {
            .exprs = SUBSLICE(fc->args, fr->names.len, fc->args.len),
            .elipsis = elipsis,
            .cmd = modifyCmd(ctx->arena, fc->modArgs, router),
            .modifier = fc->modifier,
            .location = MkSourceRange(range),
        };
        return MkSIface(CmdRunnerTI, cr);
    } else {
        // Save heap frames to VClosure, so that FrameMappers inside
        // CmdRounters can remap them into what a particular function needs.
        //
        // For now just save all heap frames that exist in scope, where these
        // functions were defined, even if a heap frame is not in use by these
        // functions.
        //
        // TODO: gather what heap frames are used by this FuncRouter and save
        // only them in VClosure.
        //
        // TODO: cache this: do mkInnerClosureRouterCmd at most once for each
        // FuncRouter

        Scope *funcParentScope = funcRouterGetAFunc(fr)->scope.parent;
        Cmd router = mkInnerClosureRouterCmd(ctx->arena, funcParentScope, fc, fr);

        ARENA_NEW(ctx->arena, Cmd, cmd) {};
        *cmd = router;

        ARENA_NEW(ctx->arena, ClosRunner, cr) {
            .modifier = fc->modifier,
            .elipsis = elipsis,
            .exprs = SUBSLICE(fc->args, fr->names.len, fc->args.len),
            .frame = {
                .stackSize = funcParentScope->frame->refs.len,
                .heapSize = 0,
            },
            .map = mkHeapFrameMap(ctx->arena, ctx->scope, funcParentScope->frame->refs, NULL),
            .cmd = MkIface(LeaveCmd, cmd),
            .location = MkSourceRange(range),
        };
        return MkSIface(ClosRunnerTI, cr);
    }
}

static Cmd narrowCmdRouterCall(
    struct pass *ctx, FuncCall *sc, Cmd cmd, NodeExprs *exprs
) {
    for (i32 i = 1; i < sc->plainArgs.len; i++) {
        CmdRouter *router = CAST(cmd, CmdRouterCmd);
        if (router == NULL) { 
            break;
        }
        Str name = IDX(sc->plainArgs, i);
        CmdName *next = CmdRouterFind(router, name);
        if (!next) {
            cmd = CmdRouterTrueFallback(router);
            if (!cmd.tab) {
                Strs parent = SUBSLICE(sc->plainArgs, 0, i);
                errorf(
                    ctx, 
                    exprRange(SUBSLICE(sc->args, 0, i + 1)),
                    "%v doesn't have sub-command %q",
                    MkIface(StrsFormatter, &parent), name
                );
            }
            break;
        }
        cmd = next->cmd;
        *exprs = SUBSLICE(*exprs, 1, exprs->len);
    }
    return cmd;
}

static Interface callCmdRouter(struct pass *ctx, FuncCall *sc) {
    if (sc->args.len == 0) {
        if (sc->modArgs.len != 1 || !StrEqual(sc->modArgs.a[0], S("help"))) {
            errorf(ctx, sc->exec->base.range, "no command specified");
            return (Interface){};
        }
    }

    Cmd cmd = {};
    NodeExprs exprs = sc->args;
    if (sc->plainArgs.len == 0) {
        cmd = MkIface(TopStackCmd, EMPTY);
    } else {
        Str first = IDX(sc->plainArgs, 0);
        CmdName *routed = CmdRouterFind(&ctx->scope->router, first);
        if (routed) {
            exprs = SUBSLICE(exprs, 1, exprs.len);
            cmd = narrowCmdRouterCall(ctx, sc, routed->cmd, &exprs);
        } else if (StrEqual(first, S("cd"))) {
            cmd = CmdCD;
            exprs = SUBSLICE(exprs, 1, exprs.len);
        } else {
            cmd = CmdSystem;
        }
    }

    i32 elipsis = 0;
    for (i32 i = 0; i < exprs.len; i++) {
        NodeExpr expr = IDX(exprs, i);
        if (expr.type == NExpand) {
            elipsis++;
        }
    }

    SourceRange range = sc->args.len > 0 ? exprRange(sc->args) : sc->exec->base.range;
    if (sc->args.len == 0) {
        cmd = MkIface(CmdRouterCmd, &Builtins);
    }
    ARENA_NEW(ctx->arena, CmdRunner, cr) {
        .exprs = exprs,
        .elipsis = elipsis,
        .cmd = modifyCmd(ctx->arena, sc->modArgs, cmd),
        .modifier = sc->modifier,
        .location = MkSourceRange(range),
    };
    return MkSIface(CmdRunnerTI, cr);
}

static void pass2Call(struct pass *ctx, FuncCall *sc, Nodes stack) {
    if (sc->router) {
        sc->exec->base.interp = callClosureRouter(ctx, sc, sc->router);
    } else {
        sc->exec->base.interp = callCmdRouter(ctx, sc);
    }
}

static FmtCmd formatAccessor(struct pass *ctx, SourceRange range, Str name) {
    VMArgsSave(ctx->vm, 1);
    ctx->vm->argstack.a[0].v = MkStr(ctx->vm->zone, name);
    Cmd root = MkIface(CmdRouterCmd, &ctx->scope->router);
    Value fmt = MkFormatAccessor(ctx->vm, PackIface(root));
    Error err = AS(fmt, Error);
    if (err.tab) {
        errorf(ctx, range, "bad formatter: %w", err);
        FREE(err);
        return (FmtCmd){};
    }

    ArenaOnFree(ctx->arena, MkStoredFreer(fmt));
    return MkIface(StoredFmtCmd, fmt.ref.ptr);
}

static bool pass2Visiter(void *arg, Node n, Nodes stack) {
    struct pass *ctx = arg;
    switch (n.type) {
    default:
        return false;
    case NFunc:
        return true;
    case NBinCmd:
        if (n.binCmd->op == COPipe) {
            NodeWalkContinue(n.binCmd->right._node, stack, pass2Visiter, arg);
            // left has its own scope and passed separately
            return true;
        }
        return false;
    case NVar: {
        if (!n.var->base.interp.tab) {
            VarDef *sv = CAST(n.var->base.semantic, VarDefTI);
            assert(sv);

            n.var->base.interp = sv->loc;
            assert(sv->loc.tab);
        }

        return false;
    }

    case NAt:
    case NColon:
    case NConvert: {
        Str name;
        switch (n.type) {
        case NAt:      name = n.at->fmt;      break;
        case NColon:   name = n.colon->fmt;   break;
        case NConvert: name = n.convert->fmt; break;
        default:       Panicf("bad node");
        }

        n.base->interp = I2SI(formatAccessor(ctx, n.base->range, name));
        return false;
    }

    }
}

static void pass2ArgDst(struct pass *ctx, SourceRange range, ArgDst *dst) {
    if (dst->fmt.len) {
        dst->fmtCmd = formatAccessor(ctx, range, dst->fmt);
    }
}

static void pass2Arguments(struct pass *ctx, SourceRange range, OptMapper *om) {
    for (i32 i = 0; i < om->shortOpts.len; i++) {
        pass2ArgDst(ctx, range, &om->shortOpts.a[i].dst);
    }
    for (i32 i = 0; i < om->longOpts.len; i++) {
        pass2ArgDst(ctx, range, &om->longOpts.a[i].dst);
    }

    for (i32 i = 0; i < om->chain.head.len; i++) {
        pass2ArgDst(ctx, range, &om->chain.head.a[i]);
    }
    for (i32 i = 0; i < om->chain.optional.len; i++) {
        pass2ArgDst(ctx, range, &om->chain.optional.a[i]);
    }
    if (om->chain.elipsis != NULL) {
        pass2ArgDst(ctx, range, om->chain.elipsis);
    }
}

static void pass2Scope(struct pass *ctx, Scope *s, Nodes stack) {
    i32 isGlobal = s->parent == NULL;
    for (i32 i = isGlobal*ctx->lastCall; i < s->calls.len; i++) {
        FuncCall *sc = s->calls.a[i];
        
        pass2Call(ctx, sc, stack);
    }

    for (i32 i = isGlobal*ctx->lastFunc; i < s->funcs.len; i++) {
        FuncDef *sf = s->funcs.a[i];

        pass2Arguments(ctx, fnRange(sf), sf->om);

        struct pass ctx2 = *ctx;
        ctx2.scope = &sf->scope;
        assert(sf->func->body.type == NBlock);
        pass2(&ctx2, sf->func->body.block->stmts, stack);
    }

    if (isGlobal
        && ctx->file != NULL
        && ctx->file->doc != NULL
        && ctx->file->doc->text.len > 0
    ) {
        Str summary = IDX(ctx->file->doc->text, 0);
        Doc prologue = {};
        if (ctx->file->doc->text.len > 1) {
            prologue = MkIface(NodeFileDescriptionDoc, ctx->file);
        }

        CmdName *cmdName = CmdRouterFind(&ctx->scope->export, S("main"));
        if (s->export.imported) {
            s->export.summary = summary;
            s->export.prologue = prologue;
        } else if (cmdName != NULL) {
            CmdRouter *main = CAST(cmdName->cmd, CmdRouterCmd);
            if (main != NULL) {
                main->summary = summary;
                main->prologue = prologue;
            }
        }
    }

    for (i32 i = isGlobal*ctx->lastPipe; i < s->pipes.len; i++) {
        PipeInstance *sp = s->pipes.a[i];

        struct pass pipeCtx = *ctx;
        pipeCtx.scope = &sp->scope;

        NodeCmdStmt cmdStmt = {
            .base.range = sp->pipe->left.base->range,
            .cmd = sp->pipe->left
        };
        NodeStmts stmts = LOCAL(NodeStmts, 1);
        APPEND_LOCAL(stmts, NodeCmdStmtToStmt(&cmdStmt));
        pass2(&pipeCtx, stmts, stack);

        sp->pipe->base.interp = MkSIface(PipeRunnerTI, mkPipeRunner(ctx, sp));
    }

    for (i32 i = isGlobal*ctx->lastChild; i < s->childs.len; i++) {
        pass2Scope(ctx, s->childs.a[i], stack);
    }
}

static void pass2(struct pass *ctx, NodeStmts stmts, Nodes stack) {
    Scope *s = ctx->scope;

    for (i32 i = 0; i < stmts.len; i++) {
        NodeWalkContinue(stmts.a[i]._node, stack, pass2Visiter, ctx);
    }
    pass2Scope(ctx, s, stack);
}

