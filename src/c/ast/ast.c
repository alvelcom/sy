// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/defer.h"
#include "core/fmt.h"
#include "core/reflection.h"

#include "ast/ast.h"
#include "ast/printer.h"

// NodeTI is defined in printer.c
TYPE_INFO_SLICE(Node, Nodes);
TYPE_INFO_FIELDS(CommentGroup)
    TIFIELD(CommentGroup, range, &SourceRangeTI),
    TIFIELD(CommentGroup, text,  &StrsTI),
END_TYPE_INFO_FIELDS
TYPE_INFO_SLICE(CommentGroup, CommentGroups);


#define OP(str, t1, t2, s1, s2, p) {    \
        .text = S(str),                 \
        .types = {t1, t2},              \
        .texts = {S(s1), S(s2)},        \
        .precedence = p,                \
    }

static const OpDef exprOps[] = {
    [ONull]   = {},
    [OPower]  = OP("**",     LSymbol, LSymbol, "*",   "*",  8),
    [OMul]    = OP("*",      LSymbol, LNull,   "*",   "",   7),
    [ODiv]    = OP("/",      LSymbol, LNull,   "/",   "",   7),
    [OIDiv]   = OP("//",     LSymbol, LSymbol, "/",   "/",  7),
    [OMod]    = OP("%",      LSymbol, LNull,   "%",   "",   7),
    [OConcat] = OP("++",     LSymbol, LSymbol, "+",   "+",  6),
    [OAdd]    = OP("+",      LSymbol, LNull,   "+",   "",   5),
    [OSub]    = OP("-",      LSymbol, LNull,   "-",   "",   5),

    [ORecover]= OP("??",     LSymbol, LSymbol, "?",   "?",  4),

    [OLt]     = OP("<",      LSymbol, LNull,   "<",   "",   3),
    [OLtE]    = OP("<=",     LSymbol, LSymbol, "<",   "=",  3),
    [OGt]     = OP(">",      LSymbol, LNull,   ">",   "",   3),
    [OGtE]    = OP(">=",     LSymbol, LSymbol, ">",   "=",  3),
    [OEq]     = OP("==",     LSymbol, LSymbol, "=",   "=",  3),
    [ONEq]    = OP("!=",     LSymbol, LSymbol, "!",   "=",  3),
    [OIn]     = OP("in",     LWord,   LNull,   "in",  "",   3),
    [ONIn]    = OP("not in", LWord,   LWord,   "not", "in", 3),

    [OAnd]    = OP("and",    LWord,   LNull,   "and", "",   2),
    [OOr]     = OP("or",     LWord,   LNull,   "or",  "",   1),
};
const OpDefs ExprOps = { (OpDef *)exprOps, ARRAY_LEN(exprOps) };

static const OpDef unaryOps[] = {
    [ONull]   = {},
    [ONot]    = OP("!",     LSymbol, LNull, "!",   "",  0),
    [OMinus]  = OP("-",     LSymbol, LNull, "-",   "",  0),
    [OPlus]   = OP("+",     LSymbol, LNull, "+",   "",  0),
};
const OpDefs UnaryOps = { (OpDef *)unaryOps, ARRAY_LEN(unaryOps) };

static const OpDef assignOps[] = {
    [ONull]   = {},
    [OMul]    = OP("*",      LSymbol, LNull,   "*",   "",   0),
    [ODiv]    = OP("/",      LSymbol, LNull,   "/",   "",   0),
    [OIDiv]   = OP("//",     LSymbol, LSymbol, "/",   "/",  0),
    [OMod]    = OP("%",      LSymbol, LNull,   "%",   "",   0),
    [OConcat] = OP("++",     LSymbol, LSymbol, "+",   "+",  0),
    [OAdd]    = OP("+",      LSymbol, LNull,   "+",   "",   0),
    [OSub]    = OP("-",      LSymbol, LNull,   "-",   "",   0),
    [ORecover]= OP("??",     LSymbol, LSymbol, "?",   "?",  0),
};
const OpDefs AssignOps = { (OpDef *)assignOps, ARRAY_LEN(assignOps) };

static const OpDef cmdOps[] = {
    [CONull] = {0},
    [COOr]   = OP("||", LSymbol, LSymbol, "|", "|", 1),
    [COAnd]  = OP("&&", LSymbol, LSymbol, "&", "&", 1),
    [COPipe] = OP("|",  LSymbol, LNull,   "|", "",  2),
};
const OpDefs CmdOps = { (OpDef *)cmdOps, ARRAY_LEN(cmdOps) };

#undef OP

typedef bool (*NodeVisiter)(Node n, void *arg, Nodes stack);

static i32 nodeWalkEx(
    Node n, NodeVisiter pre, NodeVisiter post, void *arg, Nodes stack
) {
    if (n.type == NNull) {
        return 0;
    }

    if (stack.a) {
        APPEND_LOCAL(stack, n);
    }

    defer {
        if (stack.a) {
            stack.len--;
        }
    }

    if (pre && pre(n, arg, stack)) {
        return 1;
    }

    i32 out = 1;
    switch (n.type) {
    case NNull:
        abort();
        break;
    case NSel:
        out += nodeWalkEx(n.sel->expr._node, pre, post, arg, stack);
        for (i32 i = 0; i < n.sel->sels.len; i++) {
            out += nodeWalkEx(n.sel->sels.a[i]._node, pre, post, arg, stack);
        }
        break;
    case NField:
        break;
    case NIndex:
        out += nodeWalkEx(n.index->index._node, pre, post, arg, stack);
        break;
    case NAppend:
        break;
    case NSlice:
        out += nodeWalkEx(n.slice->begin._node, pre, post, arg, stack);
        out += nodeWalkEx(n.slice->end._node, pre, post, arg, stack);
        break;
    case NColon:
        break;
    case NAt:
        break;
    case NPathSel:
        out += nodeWalkEx(NodeVarToExpr(&n.pathSel->path)._node, pre, post, arg, stack);
        break;
    case NUnderscore:
        break;
    case NVar:
        break;
    case NPath:
        break;
    case NConvert:
        out += nodeWalkEx(n.convert->body._node, pre, post, arg, stack);
        break;
    case NStr:
        break;
    case NWord:
        for (i32 i = 0; i < n.word->exprs.len; i++) {
            out += nodeWalkEx(n.word->exprs.a[i]._node, pre, post, arg, stack);
        }
        break;
    case NNum:
        break;
    case NNil:
        break;
    case NBool:
        break;
    case NQuotedStr:
        for (i32 i = 0; i < n.quotedStr->parts.len; i++) {
            out += nodeWalkEx(n.quotedStr->parts.a[i]._node, pre, post, arg, stack);
        }
        break;
    case NInlineExpr:
        out += nodeWalkEx(n.inlineExpr->expr._node, pre, post, arg, stack);
        break;
    case NInlineCmd:
        out += nodeWalkEx(n.inlineCmd->cmd._node, pre, post, arg, stack);
        break;
    case NList:
        for (i32 i = 0; i < n.list->entries.len; i++) {
            out += nodeWalkEx(n.list->entries.a[i].value._node, pre, post, arg, stack);
        }
        break;
    case NListCmd:
        out += nodeWalkEx(n.listCmd->cmd._node, pre, post, arg, stack);
        break;
    case NMap:
        for (i32 i = 0; i < n.map->entries.len; i++) {
            out += nodeWalkEx(n.map->entries.a[i].key._node, pre, post, arg, stack);
            out += nodeWalkEx(n.map->entries.a[i].value._node, pre, post, arg, stack);
        }
        break;
    case NOpt:
        out += nodeWalkEx(n.opt->var._node, pre, post, arg, stack);
        break;
    case NArg:
        out += nodeWalkEx(n.arg->var._node, pre, post, arg, stack);
        break;
    case NFunc:
        for (i32 i = 0; i < n.func->opts.len; i++) {
            NodeOpt *opt = n.func->opts.a[i];
            out += nodeWalkEx(NodeOptToNode(opt), pre, post, arg, stack);
        }
        for (i32 i = 0; i < n.func->groups.len; i++) {
            NodeArgGroup *group = n.func->groups.a[i];
            for (i32 j = 0; j < group->args.len; j++) {
                out += nodeWalkEx(NodeArgToNode(group->args.a[j]), pre, post, arg, stack);
            }
        }
        out += nodeWalkEx(n.func->body._node, pre, post, arg, stack);
        break;
    case NUnary:
        out += nodeWalkEx(n.unary->expr._node, pre, post, arg, stack);
        break;
    case NBinary:
        out += nodeWalkEx(n.binary->left._node, pre, post, arg, stack);
        out += nodeWalkEx(n.binary->right._node, pre, post, arg, stack);
        break;
    case NExec:
        for (i32 i = 0; i < n.exec->words.len; i++) {
            out += nodeWalkEx(n.exec->words.a[i]._node, pre, post, arg, stack);
        }
        break;
    case NFor:
        out += nodeWalkEx(n.for_->vars[0]._node, pre, post, arg, stack);
        out += nodeWalkEx(n.for_->vars[1]._node, pre, post, arg, stack);
        out += nodeWalkEx(n.for_->iterator._node, pre, post, arg, stack);
        out += nodeWalkEx(n.for_->chain._node, pre, post, arg, stack);
        break;
    case NForIf:
        out += nodeWalkEx(n.forIf->cond._node, pre, post, arg, stack);
        out += nodeWalkEx(n.forIf->chain._node, pre, post, arg, stack);
        break;
    case NIf:
        out += nodeWalkEx(n.if_->cond._node, pre, post, arg, stack);
        out += nodeWalkEx(n.if_->then._node, pre, post, arg, stack);
        out += nodeWalkEx(n.if_->otherwise._node, pre, post, arg, stack);
        break;

    case NWhile:
        out += nodeWalkEx(n.while_->cond._node, pre, post, arg, stack);
        out += nodeWalkEx(n.while_->body._node, pre, post, arg, stack);
        break;
    case NSwitch:
        NOT_IMPLEMENTED();
        break;
    case NSelect:
        NOT_IMPLEMENTED();
        break;
    case NBlock:
        for (i32 i = 0; i < n.block->stmts.len; i++) {
            out += nodeWalkEx(n.block->stmts.a[i]._node, pre, post, arg, stack);
        }
        break;
    case NArrow:
        out += nodeWalkEx(
            n.arrow->cmd.type ? n.arrow->cmd._node : n.arrow->expr._node,
            pre, post, arg, stack
        );
        break;
    case NBinCmd:
        out += nodeWalkEx(n.binCmd->left._node, pre, post, arg, stack);
        out += nodeWalkEx(n.binCmd->right._node, pre, post, arg, stack);
        break;
    case NForward:
        out += nodeWalkEx(n.forward->cmd._node, pre, post, arg, stack);
        break;
    case NRedirect:
        out += nodeWalkEx(n.redirect->cmd._node, pre, post, arg, stack);
        out += nodeWalkEx(n.redirect->file._node, pre, post, arg, stack);
        break;
    case NCmdStmt:
        out += nodeWalkEx(n.cmdStmt->cmd._node, pre, post, arg, stack);
        break;
    case NAssign:
        for (i32 i = 0; i < n.assign->left.len; i++) {
            out += nodeWalkEx(n.assign->left.a[i]._node, pre, post, arg, stack);
        }
        if (n.assign->rightCmd.type) {
            out += nodeWalkEx(n.assign->rightCmd._node, pre, post, arg, stack);
        } else for (i32 i = 0; i < n.assign->right.len; i++) {
            out += nodeWalkEx(n.assign->right.a[i]._node, pre, post, arg, stack);
        }
        break;
    case NExpand:
        out += nodeWalkEx(n.expand->expr._node, pre, post, arg, stack);
        break;
    case NImport:
        break;
    case NFile:
        for (i32 i = 0; i < n.file->stmts.len; i++) {
            out += nodeWalkEx(n.file->stmts.a[i]._node, pre, post, arg, stack);
        }
        break;
    }

    if (post) {
        post(n, arg, stack);
    }

    return out;
}

i32 NodeWalkEx(Node n, bool visiter(Node n, void *arg, Nodes stack), void *arg) {
    Nodes stack = LOCAL(Nodes, 128);
    return nodeWalkEx(n, visiter, NULL, arg, stack);
}

/*
 * Node Walk --- a simple pre-order wrapper
 */
struct walkExWrapper {
    bool (*visiter)(Node n, void *arg);
    void *arg;
};
bool exWrapper(Node n, void *arg, Nodes stack) {
    struct walkExWrapper *wrapper = arg;
    return wrapper->visiter(n, wrapper->arg);
}

i32 NodeWalk(Node n, bool visiter(Node n, void *arg), void *arg) {
    struct walkExWrapper wrapper = { visiter, arg };
    return nodeWalkEx(n, exWrapper, NULL, &wrapper, (Nodes){});
}

/*
 * Lexem finder
 */
struct lexemFinder {
    Arena  *arena;
    SourcePos pos;
    Nodes  result;
};

bool lexemFinder(Node n, void *arg, Nodes stack) {
    struct lexemFinder *finder = arg;

    if (n.base->range.begin >= finder->pos || n.base->range.end < finder->pos) {
        // skip irrelevant parts
        return true;
    }

    for (i32 i = finder->result.len; i < stack.len; i++) {
        APPEND_ARENA(finder->arena, finder->result, stack.a[i]);
    }
    return false;
}

Nodes NodeFindByPos(Arena *a, Node n, SourcePos pos) {
    struct lexemFinder finder = { a, pos };
    NodeWalkEx(n, lexemFinder, &finder);
    return finder.result;
}


// NodeExprAsStr tries to evaluate a node (but not too hard) and returns an invalid
// string with length -1, if it can't
Str NodeExprAsStr(Arena *a, NodeExpr n) {
    switch (n.type) {
    default:
        return (Str){ 0, -1 };
    case NStr:
        return n.str->str;
    case NWord:
        if (n.word->exprs.len == 0) {
            return EmptyStr;
        } else if (n.word->exprs.len == 1) {
            return NodeExprAsStr(a, n.word->exprs.a[0]);
        } else {
            Arena tmp = {};
            defer { FreeArena(&tmp); }
            Strs exprs = NodeExprsAsStrs(a, n.word->exprs);
            if (exprs.len != n.word->exprs.len) {
                return (Str){ 0, -1 };
            }
            return StrJoin(a, exprs, S(""));
        }
        break;
    // you see, not too hard
    }
}

Strs NodeExprsAsStrs(Arena *a, NodeExprs exprs) {
    Strs out = {};
    for (i32 i = 0; i < exprs.len; i++) {
        Str s = NodeExprAsStr(a, exprs.a[i]);
        if (s.len < 0) {
            break;
        }
        APPEND_ARENA(a, out, s);
    }
    return out;
}
