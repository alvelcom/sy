// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <pthread.h>
#include <string.h>
#include <sys/param.h>
#include <sys/resource.h>
#include <unistd.h>

#include "core/buffered_io.h"
#include "core/bytes.h"
#include "core/defer.h"
#include "core/error.h"
#include "core/freer.h"
#include "core/reflection.h"

#include "ast/printer.h"
#include "asteval/eval.h"
#include "richtext/doc.h"
#include "vm/type_accessors_proto.h"
#include "vm/type_coproc.h"
#include "vm/type_error.h"
#include "vm/type_fd_proto.h"
#include "vm/vtype_ops.h"

static Value expression(VM *vm, NodeExpr expr);
static Error match(VM *vm, NodeExpr expr, CONSUME Value v);
static Error selUpdate(
    VM *vm, enum ExprOperator mutOp, NodeSel *sel, CONSUME Value right
);
static Value selRead(VM *vm, NodeSel *sel);
static Value convert(VM *vm, CONSUME Value in, NodeConvert *node);

Error EvalWord(VM *vm, MemValue *out, NodeWord w);

// enrich an error with a stack trace
static always_inline Error enrich(VM *vm, SourceRange range, Error err) {
    if (likely(!err.tab)) {
        return NoError;
    }
    if (err.tab == &VMStackTraceError
        || err.tab == &ErrorsError
        || err.tab == &VMContinueError
        || err.tab == &VMBreakError
        || err.tab == &VMReturnError
    ) {
        return err;
    }
    PUSH(Value, vm->fakePC) = MkSourceRange(range);
    return MkStackTrace(vm, err);
}

static always_inline Value enrichValue(VM *vm, SourceRange range, Value value) {
    Error err = AS(value, Error);
    if (unlikely(err.tab)) {
        return PackIface(enrich(vm, range, err));
    }
    return value;
}

/*
 * Statements
 */

static Error applyMutOperation(
    VM *vm, enum ExprOperator mutOp,
    MemValue *left, CONSUME Value right
) {
    if (mutOp == ONull) {
        MSet(left, right);
        return NoError;
    }
    if (mutOp == ORecover) {
        if (VType(left->v) == VNull) {
            MSet(left, right);
        } else {
            VRelease(right);
        }
        return NoError;
    }

    MutOperation op = LookupMutOperaton(mutOp, VType(left->v), VType(right));
    if (op == NULL) {
        VRelease(right);

        return Errorf(
            "binop",
            "Augmented assign '%s=' is not defined for %s and %s",
            IDX(AssignOps, mutOp).text,
            VTypeName(left->v), VTypeName(right)
        );
    }
    return op(vm->zone, left, right);
}

static Error augmentedAssign(VM *vm, NodeAssign *assign, ExValues right) {
    OpDef opDef = IDX(AssignOps, assign->op);

    if (ExValuesLen(right) != 1) {
        MCleanAll(E2Ms(right));
        return Errorf(
            "assign",
            "operator '%s=' expects exactly one argument on the right (got %zd)",
            opDef.text, ExValuesLen(right)
        );
    }
    Value param = ExIterTake(right, ExIterBegin(right));

    assert(assign->left.len == 1);
    NodeExpr left = assign->left.a[0];

    switch (left.type) {
    case NVar: {
        VarRef var = FollowVarLoc(vm, assign->left.a[0].var->base.interp);
        if (var.mu) NSyncMuLock(var.mu);
        Error err = applyMutOperation(vm, assign->op, var.mem, param);
        if (var.mu) NSyncMuUnlock(var.mu);
        return enrich(vm, assign->base.range, err);
    }

    case NSel:
        return selUpdate(vm, assign->op, left.sel, param);

    default:
    }
    Panicf("not reachable");
}

static Error assignAssign(VM *vm, NodeAssign *assign, ExValues right) {
    if (IsThreadCanceled()) {
        MCleanAll(E2Ms(right));
        return enrich(vm, assign->base.range, ErrInterrupted);
    }

    if (assign->op) {
        return augmentedAssign(vm, assign, right);
    }

    DEFINE_LOCAL_SLICE(ExValues, left, assign->left.len + 1)

    for (i32 i = 0; i < assign->left.len; i++) {
        if (assign->left.a[i].type == NExpand) {
            APPEND_LOCAL(left, (MemValue){{ .type = VExpand }});
        }
        APPEND_LOCAL(left, (MemValue){});
    }

    Error err = ExValuesAssign(vm->zone, left, right);
    if (err.tab) {
        return enrich(vm, assign->base.range, err);
    }

    for (i32 i = 0, j = 0; i < assign->left.len; i++, j++) {
        NodeExpr leftAST = assign->left.a[i];
        if (leftAST.type == NExpand) {
            leftAST = leftAST.expand->expr;
            j++;
        }

        TRY(match(vm, leftAST, MTake(&IDX(left, j))));
    }

    return NoError;
}


static Error assignCmd(VM *vm, NodeAssign *assign) {
    PUSH(bool, vm->inEnabled) = false;

    struct {
        ARC1 arc;
        Capture c;
    } *out = NEW(*out);
    out->c = (Capture){};
    out->arc = MkARC(true, 1, MkIface(CaptureFreer, &out->c));

    Sink saved = SinkSaveState(&vm->out);
    defer { SinkRestoreState(&vm->out, &saved); }
    vm->out.imp = MkIface(CaptureSinkImp, &out->c);
    vm->out.arc = &out->arc.arc;

    Error err = EvalCmd(vm, assign->rightCmd);
    FREE(SinkFlushln(&vm->out));
    ExValues right = CaptureClose(&out->c);
    if (err.tab) {
        MCleanAll(E2Ms(right));
        return err;
    }

    return assignAssign(vm, assign, right);
}

static Error assignExpr(VM *vm, NodeAssign *assign) {
    DEFINE_LOCAL_SLICE(ExValues, right, 2 * assign->right.len)

    for (i32 i = 0; i < assign->right.len; i++) {
        NodeExpr expr = assign->right.a[i];
        if (expr.type == NExpand) {
            APPEND_LOCAL(right, (MemValue){{ .type = VExpand }});
            expr = expr.expand->expr;
        }
        APPEND_LOCAL(right, (MemValue){});
        Error err = EvalExpr(vm, &LAST(right), expr);
        if (err.tab) {
            MCleanAll(E2Ms(right));
            return err;
        }
    }

    return assignAssign(vm, assign, right);
}

static Error assign(VM *vm, NodeAssign *assign) {
    return (assign->rightCmd.type ? assignCmd : assignExpr)(vm, assign);
}

Error EvalStmts(VM *vm, NodeStmts stmts) {
    for (i32 i = 0; i < stmts.len; i++) {
        if (IsThreadCanceled()) {
            return enrich(vm, stmts.a[i].base->range, ErrInterrupted);
        }
        Error err = EvalStmt(vm, stmts.a[i]);
        if (err.tab) {
            return err;
        }
    }
    return NoError;
}

Error EvalStmt(VM *vm, NodeStmt stmt) {
    switch (stmt.type) {
    case NCmdStmt: return EvalCmd(vm, stmt.cmdStmt->cmd);
    case NAssign:  return assign(vm, stmt.assign);
    case NFunc:   return NoError;
    case NImport: return NoError;
    default:
        PANICF("Node '%t' is not implemented", (MkIface(NodeFormatter, &stmt._node)));
        return (Error){};
    }
}

/*
 * Commands
 */
static Error exec_(VM *vm, NodeExec *);
static Error run(VM *vm, Interface extra);
static Error for_(VM *vm, NodeFor *);
static Error if_(VM *vm, NodeIf *);
static Error while_(VM *vm, NodeWhile *);
static Error arrow(VM *vm, NodeArrow *);
static Error pipe_(VM *vm, NodeBinCmd *);
static Error and(VM *vm, NodeBinCmd *);
static Error or(VM *vm, NodeBinCmd *);
static Error redirect(VM *vm, NodeRedirect *);
static Error forward(VM *vm, NodeForward *);

Error EvalCmd(VM *vm, NodeCmd cmd) {
    switch (cmd.type) {
    case NNull:     return NoError;
    case NBlock:    return EvalStmts(vm, cmd.block->stmts);
    case NExec:     return exec_(vm, cmd.exec);
    case NFor:      return for_(vm, cmd.for_);
    case NIf:       return if_(vm, cmd.if_);
    case NWhile:    return while_(vm, cmd.while_);
    case NArrow:    return arrow(vm, cmd.arrow);

    case NRedirect: return redirect(vm, cmd.redirect);
    case NForward:  return forward(vm, cmd.forward);
    case NBinCmd:
        switch (cmd.binCmd->op) {
        case COPipe: return pipe_(vm, cmd.binCmd);
        case COAnd:  return and(vm, cmd.binCmd);
        case COOr:   return or(vm, cmd.binCmd);
        default:     NOT_IMPLEMENTED();
        }

    default:
        return Errorf(
            "cmd", "Node '%t' is not implemented", MkIface(NodeFormatter, &cmd._node)
        );
    }
}

static Error makeArgsFrame(VM *vm, NodeExprs exprs, i32 elipsis) {
    VMArgsSave(vm, exprs.len + elipsis);

    for (i32 i = 0, j = 0; i < exprs.len; i++, j++) {
        NodeExpr expr = IDX(exprs, i);
        if (!expr.type) {
            continue;
        }
        bool expand = false;
        if (expr.type == NExpand) {
            expand = true;
            expr = expr.expand->expr;
        }

        Value v = expression(vm, expr);
        Error err = AS(v, Error);
        if (err.tab) {
            VMArgsRestore(vm);
            return err;
        }
        if (expand && VType(v) == VNull) {
            v = MkEmptyList;
        }

        ValueTypeTab *tab = VTypeTab(v);
        if (expand && !VTabHasIndexTake(tab)) {
            VMArgsRestore(vm);
            VRelease(v);
            return enrich(vm, expr.base->range, Errorf(
                "expand", "can't expand %s", tab->name
            ));
        }

        MSet(&REV(vm->argstack, j), v);
        if (expand) {
            j++;
            REV(vm->argstack, j) = (MemValue){{ .type = VExpand }};
        }
    }

    return NoError;
}

static Error execClosRunner(VM *vm, ClosRunner *cr) {
    TRY(makeArgsFrame(vm, cr->exprs, cr->elipsis));

    PUSH(Value, vm->fakePC) = cr->location;
    MemValues parent = vm->stack;

    VMEnterFrame(vm, cr->frame);
    for (i32 i = 0; i < cr->map.len; i++) {
        i32 idx = cr->map.a[i];
        if (idx >= 0) {
            IDX(vm->stack, i).v = MBorrow(&IDX(parent, idx));
        }
    }

    switch (cr->modifier) {
    case RMRun: {
        return ICALL(cr->cmd, Run, vm);
    }
    case RMDefer:
    case RMWrap: {
        Value closure = MkClosure(
            vm->zone, PackIface(cr->cmd), cr->frame, vm->stack
        );
        VMLeave(vm);
        Value wrap = MkWrapCmd(vm, closure, cr->location);
        if (cr->modifier == RMWrap) {
            return SinkPut(&vm->out, wrap);
        } else {
            VMDefer(vm, wrap);
        }

        return NoError;
    }
    }

    Panicf("not reachable");
}

static Error execCmdRunner(VM *vm, CmdRunner *cr) {
    TRY(makeArgsFrame(vm, cr->exprs, cr->elipsis));

    switch (cr->modifier) {
    case RMRun: {
        MemValues oldStack = vm->stack;

        PUSH(Value, vm->fakePC) = cr->location;
        Error err = ICALL(cr->cmd, Run, vm);
        if (vm->stack.a != oldStack.a
            || vm->stack.len != oldStack.len
            || vm->stack.cap != oldStack.cap
        ){
            Value cmd = PackIface(cr->cmd);
            Panicf("stack check: %v messed up the stack", MkIface(ValueTI, &cmd));
        }
        return err;
    }
    case RMDefer: {
        Value wrap = MkWrapCmd(vm, PackIface(cr->cmd), cr->location);
        VMDefer(vm, wrap);
        return NoError;
    }
    case RMWrap: {
        Value wrap = MkWrapCmd(vm, PackIface(cr->cmd), cr->location);
        return SinkPut(&vm->out, wrap);
    }
    }

    Panicf("not reachable");
}

static Error run(VM *vm, Interface extra) {
    CmdRunner *cr = CAST(extra, CmdRunnerTI);
    if (cr) {
        return execCmdRunner(vm, cr);
    }

    ClosRunner *omr = CAST(extra, ClosRunnerTI);
    if (omr) {
        return execClosRunner(vm, omr);
    }

    PANICF("unknown type %t", extra);
}

static Error exec_(VM *vm, NodeExec *e) {
    if (!vm->inEnabled) {
        Source saved = SourceSaveState(&vm->in);
        defer { SourceRestoreState(&vm->in, &saved); }

        return enrich(vm, e->base.range, run(vm, e->base.interp));
    } else {
        return enrich(vm, e->base.range, run(vm, e->base.interp));
    }
}

static Error matchBorrow(VM *vm, NodeExpr expr, CONSUME Value v) {
    while (expr.type == NConvert) {
        v = convert(vm, v, expr.convert);
        Error err = AS(v, Error);
        if (err.tab) {
            return err;
        }
        expr = expr.convert->body;
    }

    switch (expr.type) {
    case NUnderscore: {
        VRelease(v);
        return NoError;
    }

    case NSel: {
        return selUpdate(vm, ONull, expr.sel, v);
    }

    case NVar: {
        VarRef var = FollowVarLoc(vm, expr.var->base.interp);

        if (var.mu) NSyncMuLock(var.mu);
        MClean(var.mem);
        var.mem->v = v;
        if (var.mu) NSyncMuUnlock(var.mu);

        return NoError;
    }

    case NList: {
        defer { VRelease(v); }

        ValueTypeTab *tab = VTypeTab(v);
        if (!VTabHasIndexTake(tab)) {
            return enrich(vm, expr.base->range, Errorf(
                "match", "type %q can't be matched to a list", tab->name
            ));
        }
        isize len = tab->Len(v);
        if (len != expr.list->entries.len) {
            return enrich(vm, expr.base->range, Errorf(
                "match", "can't match a list of length %zd, expected a list of length %zd",
                len, expr.list->entries.len
            ));
        }
        for (isize i = 0; i < len; i++) {
            NodeListEntry *entry = &expr.list->entries.a[i];
            Value cur = tab->IndexTake(v, i);
            if (IS(cur, Error)) {
                return enrich(vm, entry->base.range, Errorf(
                    "match", "can't extract %zd element from a list", i
                ));
            }

            TRY(match(vm, entry->value, cur));
        }
        return NoError;
    }

    case NQuotedStr: {
        defer { VRelease(v); }
        if (!VIsStr(v)) {
            return enrich(vm, expr.base->range, Errorf(
                "match", "type %q can't be matched to a string", VTypeName(v)
            ));
        }
        Str input = VStrRef(&v);

        NodeExprs parts = expr.quotedStr->parts;
        if (parts.len == 1 && parts.a[0].type == NStr) {
            Str expected = parts.a[0].str->str;
            if (StrEqual(input, expected)) {
                return NoError;
            }
            return enrich(vm, expr.base->range, Errorf(
                "match", "%q doesn't match", input
            ));
        }
        if (parts.len == 0) {
            if (input.len == 0) {
                return NoError;
            }
            return enrich(vm, expr.base->range, Errorf(
                "match", "expected empty string, but got %q", input
            ));
        }
        if (parts.a[0].type == NStr) {
            Str prefix = parts.a[0].str->str;
            if (!StrHasPrefix(input, prefix)) {
                return enrich(vm, parts.a[0].str->base.range, Errorf(
                    "match", "prefix doesn't match %q", input
                ));
            }
            input = SUBSLICE(input, prefix.len, input.len);
            parts = SUBSLICE(parts, 1, parts.len);
        }
        if (parts.len > 0 && LAST(parts).type == NStr) {
            Str suffix = LAST(parts).str->str;
            if (!StrHasSuffix(input, suffix)) {
                return enrich(vm, LAST(parts).str->base.range, Errorf(
                    "match", "suffix doesn't match %q", input
                ));
            }
            input = SUBSLICE(input, 0, input.len - suffix.len);
            parts = SUBSLICE(parts, 0, parts.len - 1);
        }

        if (parts.len > 1) {
            SourceRange range = {
                .begin = parts.a[0].base->range.begin,
                .end   = LAST(parts).base->range.end,
            };
            return enrich(vm, range, Errorf(
                "match", "too many pattern-matching components"
            ));
        }
        NodeExpr next = parts.a[0];
        if (next.type == NInlineExpr) {
            next = next.inlineExpr->expr;
        }
        return match(vm, next, MkStr(vm->zone, input));
    }

    default:
        VRelease(v);
        return enrich(vm, expr.base->range, Errorf(
            "match", "%s can't be matched", NodeNames[expr.type]
        ));
    }
}

static Error match(VM *vm, NodeExpr expr, CONSUME Value v) {
    return matchBorrow(vm, expr, VUnBorrow(v));
}

struct forIterator {
    VM *vm;
    NodeFor *f;
    i64  iteration;
    bool emptyChain;
};

static bool isEmptyChain(NodeCmd cmd) {
    switch (cmd.type) {
    case NNull:  return true;
    case NForIf: return isEmptyChain(cmd.forIf->chain);
    default:     return false;
    }
}

static Error forChain(VM *vm, NodeCmd chain, CONSUME Value current) {
    switch (chain.type) {
    case NNull:  return SinkPut(&vm->out, current);
    case NForIf: {
        Value cond = expression(vm, chain.forIf->cond);
        Error err = AS(cond, Error);
        if (err.tab) {
            VRelease(current);
            return err;
        }
        if (VType(cond) != VBool && VType(cond) != VNull) {
            VRelease(current);
            defer { VRelease(cond); }
            return enrich(
                vm, chain.forIf->cond.base->range, Errorf(
                    "if", "if condition must be a bool, instead got ",
                    VTypeName(cond)
                )
            );
        }
        if (VIsTrue(cond)) {
            return forChain(vm, chain.forIf->chain, current);
        } else {
            VRelease(current);
            return NoError;
        }
    }
    default: {
        VRelease(current);
        return EvalCmd(vm, chain);
    }
    }
}

static Error for1Iterate(void *self, CONSUME Value v) {
    struct forIterator *it = self;

    i64 iteration = it->iteration++;
    i8 var = 0;
    if (it->f->vars[1].type != NNull) {
        var = 1;
        Error err = match(it->vm, it->f->vars[0], MkInt(iteration));
        if (err.tab) {
            VRelease(v);
            return err;
        }
    }

    Error err = {};
    if (it->emptyChain) {
        err = matchBorrow(it->vm, it->f->vars[var], VBorrow(v));
    } else {
        err = match(it->vm, it->f->vars[var], v);
        v = MkNull;
    }
    if (err.tab) {
        VRelease(v);
        return err;
    }

    err = forChain(it->vm, it->f->chain, v);
    if (err.tab == &VMBreakError) {
        intptr_t level = (intptr_t)err.self;
        return level ? MkBreak(level - 1) : ErrStop;
    }
    if (err.tab == &VMContinueError) {
        intptr_t level = (intptr_t)err.self;
        return level ? MkContinue(level - 1) : NoError;
    }
    return err;
}

static Error for2Iterate(void *self, CONSUME Value key, CONSUME Value value) {
    struct forIterator *it = self;

    Error err = match(it->vm, it->f->vars[0], key);
    if (err.tab) {
        VRelease(value);
        return err;
    }

    if (it->f->vars[1].type != NNull) {
        if (it->emptyChain) {
            err = matchBorrow(it->vm, it->f->vars[1], VBorrow(value));
        } else {
            err = match(it->vm, it->f->vars[1], value);
            value = MkNull;
        }
        if (err.tab) {
            VRelease(value);
            return err;
        }
    }

    err = forChain(it->vm, it->f->chain, value);
    if (err.tab == &VMBreakError) {
        intptr_t level = (intptr_t)err.self;
        return level ? MkBreak(level - 1) : ErrStop;
    }
    if (err.tab == &VMContinueError) {
        intptr_t level = (intptr_t)err.self;
        return level ? MkContinue(level - 1) : NoError;
    }
    return err;
}

static Error forOverSource(VM *vm, NodeFor *f) {
    if (!vm->inEnabled) {
        return NoError;
    }
    bool batching = vm->out.batchingEnabled;
    Error err = SinkBatching(&vm->out, true);
    if (err.tab) {
        return ErrJoin(err, SinkBatching(&vm->out, batching));
    }

    vm->inEnabled = false;
    Source src = vm->in;
    vm->in = (Source){};
    InitSource(&vm->in);
    defer {
        FinalizeSource(&vm->in);
        vm->in = src;
        vm->inEnabled = true;
    };

    struct forIterator it = {
        .vm = vm,
        .f = f,
        .iteration = 0,
        .emptyChain = isEmptyChain(f->chain),
    };

    for (;;) {
        Value v = SourceNext(vm->zone, &src);
        err = AS(v, Error);
        if (ErrEq(err, ErrEOF)) {
            FREE(err);
            err = NoError;
            break;
        }
        if (err.tab) {
            break;
        }

        err = for1Iterate(&it, v);
        if (ErrEq(err, ErrStop)) {
            FREE(err);
            err = NoError;
            break;
        }
        if (err.tab) {
            break;
        }
    }
    return ErrJoin(err, SinkBatching(&vm->out, batching));
}

static Error forOverExpr(VM *vm, NodeFor *f, NodeExpr expr) {
    Value v = expression(vm, expr);
    Error err = AS(v, Error);
    if (err.tab) {
        return err;
    }

    struct forIterator it = {
        .vm = vm,
        .f = f,
        .iteration = 0,
        .emptyChain = isEmptyChain(f->chain),
    };

    ValueTypeTab *tab = VTypeTab(v);
    if (f->vars[1].type == NNull && VTabHasIterate(tab)) {
        err = VIterate(v, MkFunc(ValueIterator, for1Iterate, &it));
    } else if (f->vars[1].type != NNull && VTabHasMkKVIterator(tab)) {
        err = VIterate2(v, MkFunc(KeyValueIterator, for2Iterate, &it));
    } else if (VTabHasIterate(tab)) {
        err = VIterate(v, MkFunc(ValueIterator, for1Iterate, &it));
    } else if (VTabHasMkKVIterator(tab)) {
        err = VIterate2(v, MkFunc(KeyValueIterator, for2Iterate, &it));
    } else {
        defer { VRelease(v); }
        return enrich(vm, expr.base->range, Errorf("for-in",
            "can't iterate on type %s", tab->name
        ));
    }

    return enrich(vm, f->base.range, err);
}

static Error for_(VM *vm, NodeFor *f) {
    if (!f->iterator.type) {
        return forOverSource(vm, f);
    }
    return forOverExpr(vm, f, f->iterator);
}

static Error if_(VM *vm, NodeIf *node) {
    Value v = expression(vm, node->cond);
    Error err = AS(v, Error);
    if (err.tab) {
        return err;
    }

    if (VType(v) != VBool && VType(v) != VNull) {
        defer { VRelease(v); }
        return enrich(
            vm, node->cond.base->range,
            Errorf("if", "if condition must be a bool, instead got ", VTypeName(v))
        );
    }

    return EvalCmd(vm, VIsTrue(v) ? node->then : node->otherwise);
}

static Error while_(VM *vm, NodeWhile *node) {
    for (;;) {
        Value v = expression(vm, node->cond);
        Error err = AS(v, Error);
        if (err.tab) {
            return err;
        }

        if (VType(v) != VBool && VType(v) != VNull) {
            defer { VRelease(v); }
            return enrich(
                vm, node->cond.base->range,
                Errorf("while", "while condition must be a bool, instead got ", VTypeName(v))
            );
        }
        if (!VIsTrue(v)) {
            return NoError;
        }

        err = EvalCmd(vm, node->body);
        if (err.tab) {
            if (err.tab == &VMBreakError) {
                intptr_t level = (intptr_t)err.self;
                return level ? MkBreak(level - 1) : NoError;
            }
            if (err.tab == &VMContinueError) {
                intptr_t level = (intptr_t)err.self;
                if (level) {
                    return MkContinue(level - 1);
                }
            }
            return err;
        }
    }
}

static Error arrow(VM *vm, NodeArrow *arrow) {
    if (arrow->cmd.type) {
        return EvalCmd(vm, arrow->cmd);
    }

    Value v = expression(vm, arrow->expr);
    Error err = AS(v, Error);
    if (err.tab) {
        return err;
    }

    return SinkPut(&vm->out, v);
}

struct pipeThreadArg {
    ThreadControl tc;

    // in
    VM vm;
    NodeCmd cmd;

    // out
    Error err;
};

void *pipeThread(void *voidArg) {
    struct pipeThreadArg *arg = voidArg;
    ThisThread = &arg->tc;

    ThreadSetName(S("pipe"));

    VM *vm = &arg->vm;
    arg->err = NoError;

    defer {
        arg->err = JOIN_ERRORS(
            VMLeaveDefers(vm, arg->err),
            SinkFlushln(&vm->out),
            SinkFlushln(&vm->err)
        );
        FinalizeSink(&arg->vm.out);
        FinalizeSink(&arg->vm.err);

        ThreadControlDone(ThisThread);
    };

    arg->err = EvalCmd(vm, arg->cmd);

    return NULL;
}

struct PipeARCs {
    SrcImp  read;
    SinkImp write;
    ARC    *readFreer;
    ARC    *writeFreer;
    Job     readCloser;
    Job     writeCloser;
    // or
    Error  err;
};

static struct PipeARCs mkValuePipe() {
    struct {
        Freer onFullClose;
        ARC1  readerARC;
        ARC1  writerARC;
        Pipe  pipe;
    } *p = NEW(*p);

    const u32 pipeSize = 4096 / sizeof(StreamItem);
    StreamItems ring = MAKE_SLICE(StreamItems, 0, pipeSize);
    p->onFullClose = MkIface(MallocFreer, (void *)ring.a);

    p->pipe = InitPipe(
        pipeSize, ring.a, MkIface(MallocFreer1, &p->onFullClose)
    );
    Pipe *pipe = &p->pipe;

    p->readerARC = MkARC(false, 1, MkIface(PipeReadFreer,  pipe));
    p->writerARC = MkARC(false, 1, MkIface(PipeWriteFreer, pipe));

    return (struct PipeARCs){
        .read        = MkIface(PipeSrcImp,  pipe),
        .write       = MkIface(PipeSinkImp, pipe),
        .readFreer   = &p->readerARC.arc,
        .writeFreer  = &p->writerARC.arc,
        .readCloser  = MkIface(PipeReadCloser, pipe),
        .writeCloser = MkIface(PipeWriteCloser, pipe),
    };
}

static struct PipeARCs mkOSPipe(Zone *z) {
    int fds[2];
    if (pipe2(fds, O_CLOEXEC)) {
        return (struct PipeARCs){
            .err = Errorf("pipe", "can't create a pipe: %w", LastErrNo())
        };
    }
    Value reader = MkVFD(z, fds[0], false);
    Value writer = MkVFD(z, fds[1], true);

    T3(SrcImp, ARCPtr, Error)  src  = VTypeTab(reader)->AsSource(reader);
    T3(SinkImp, ARCPtr, Error) sink = VTypeTab(writer)->AsSink(writer);
    if (src._3.tab || sink._3.tab) {
        ARCFree(sink._2);
        ARCFree(src._2);
        return (struct PipeARCs){ .err = ErrJoin(src._3, sink._3) };
    }

    return (struct PipeARCs){
        .read = src._1,
        .write = sink._1,
        .readFreer = src._2,
        .writeFreer = sink._2,
        .readCloser  = MkIface(vFDCloser, VStored(reader)),
        .writeCloser = MkIface(vFDCloser, VStored(writer)),
    };
}

static Error pipe_(VM *vm, NodeBinCmd *cmd) {
    PipeRunner *pr = MUST_CAST(cmd->base.interp, PipeRunnerTI);

    struct PipeARCs pipe;
    if (pr->useOSPipe) {
        pipe = mkOSPipe(vm->zone);
    } else {
        pipe = mkValuePipe();
    }
    if (pipe.err.tab) {
        return enrich(vm, cmd->base.range, pipe.err);
    }

    struct pipeThreadArg arg = {
        .vm = {},
        .cmd = pr->body,
        .err = NoError,
    };
    InitThreadControl(&arg.tc);
    defer { FreeThreadControl(&arg.tc); }

    VMNewThread(&arg.vm, vm);
    defer { FreeVM(&arg.vm); }

    arg.vm.fakePC = MkSourceRange(cmd->base.range);
    VMEnter(&arg.vm, pr->copyStack.len);
    for (i32 i = 0; i < pr->copyStack.len; i++) {
        i32 j = pr->copyStack.a[i];
        arg.vm.stack.a[i].v = VBorrow(vm->stack.a[j].v);
    }

    SWAP(arg.vm.in, vm->in);
    bool savedInEnabled = vm->inEnabled;
    arg.vm.inEnabled = vm->inEnabled;
    defer {
        SWAP(arg.vm.in, vm->in);
        vm->inEnabled = savedInEnabled;
    }

    Source savedIn = SourceSaveState(&vm->in);
    vm->in.imp = pipe.read;
    vm->in.arc = pipe.readFreer;
    vm->inEnabled = true;

    arg.vm.out.imp = pipe.write;
    arg.vm.out.arc = pipe.writeFreer;

    arg.vm.err.imp = vm->err.imp;
    arg.vm.err.arc = ARCClone(vm->err.arc);

    Error err = {};
    {
        defer { SourceRestoreState(&vm->in, &savedIn); }

        i32 code = pthread_create(&arg.tc.tid, NULL, pipeThread, &arg);
        if (code) {
            return Errorf("pipe", "can't create a thread: %v", ErrNo(code));
        }

        err = EvalCmd(vm, cmd->right);
    }

    ThreadControlWait(&arg.tc);
    pthread_join(arg.tc.tid, NULL);
    VMStatAdd(&vm->stat, arg.vm.stat);

    return ErrJoin(err, ErrSkip(ErrSkip(arg.err, ErrInterrupted), ErrEnough));
}

static Error and(VM *vm, NodeBinCmd *cmd) {
    Error err = EvalCmd(vm, cmd->left);
    if (err.tab) {
        return err;
    }
    return EvalCmd(vm, cmd->right);
}

static Error or(VM *vm, NodeBinCmd *cmd) {
    Error err = EvalCmd(vm, cmd->left);
    if (!err.tab) {
        return NoError;
    }
    FREE(err);
    return EvalCmd(vm, cmd->right);
}

static Error redirectStdout(VM *vm, int fd, NodeCmd cmd) {
    struct {
        ARC1 arc;
        DirectWriter dw;
    } *p = NEW(*p);

    p->dw = MkFDWriter(fd);
    p->arc = MkARC(
        true, 1,
        MkFDCloser(fd)
    );

    Sink saved = SinkSaveState(&vm->out);
    defer { SinkRestoreState(&vm->out, &saved); }
    vm->out.imp = MkIface(DirectWriterSinkImp, &p->dw);
    vm->out.arc = &p->arc.arc;

    return UNTIL_ERROR(
        EvalCmd(vm, cmd),
        SinkFlushln(&vm->out)
    );
}

static Error redirectStdin(VM *vm, int fd, NodeCmd cmd) {
    struct {
        ARC1 arc;
        DirectReader dr;
        struct LockedLineReader imp;
        char ALIGN16 buf[4096];
    } *p = NEW(*p);

    p->imp = (struct LockedLineReader){
        .r = MkFDReader(fd),
        .buf = (Bytes){ p->buf, 0, sizeof(p->buf) },
    };
    p->dr = MkIface(LockedLineReader, &p->imp);
    p->arc = MkARC(true, 1, MkFDCloser(fd));

    Source saved = SourceSaveState(&vm->in);
    defer { SourceRestoreState(&vm->in, &saved); }

    vm->in.imp = MkIface(DirectReaderSrcImp, &p->dr);
    vm->in.arc = &p->arc.arc;
    PUSH(bool, vm->inEnabled) = true;

    return EvalCmd(vm, cmd);
}

static Error forward(VM *vm, NodeForward *fwd) {
    if (vm->inEnabled) {
        return Errorf("forward", "Using '>>' in a situation, when a command already has input");
    }

    PUSH(bool, vm->inEnabled) = true;
    return EvalCmd(vm, fwd->cmd);
}

static Error redirect(VM *vm, NodeRedirect *redir) {
    MemValue expr = {};
    Error err = EvalExpr(vm, &expr, redir->file);
    if (err.tab) {
        MClean(&expr);
        return err;
    }

    const ValueTypeTab *tab = VTypeTab(expr.v);
    if (redir->direction == NRTo && tab->AsSink != NULL) {
        T3(SinkImp, ARCPtr, Error) ret = tab->AsSink(expr.v);
        if (ret._3.tab) {
            return enrich(vm, redir->base.range, ret._3);
        }

        Sink saved = SinkSaveState(&vm->out);
        defer { SinkRestoreState(&vm->out, &saved); }
        vm->out.imp = ret._1;
        vm->out.arc = ret._2;

        return UNTIL_ERROR(
            EvalCmd(vm, redir->cmd),
            SinkFlushln(&vm->out)
        );
    }
    if (redir->direction == NRFrom && tab->AsSource != NULL) {
        T3(SrcImp, ARCPtr, Error) ret = tab->AsSource(expr.v);
        if (ret._3.tab) {
            return enrich(vm, redir->base.range, ret._3);
        }

        Source saved = SourceSaveState(&vm->in);
        defer { SourceRestoreState(&vm->in, &saved); }
        vm->in.imp = ret._1;
        vm->in.arc = ret._2;
        PUSH(bool, vm->inEnabled) = true;

        return UNTIL_ERROR(
            EvalCmd(vm, redir->cmd),
            SinkFlushln(&vm->out)
        );
    }

    int flags = 0;
    switch (redir->direction) {
    case NRTo:     flags = O_WRONLY | O_CREAT | O_TRUNC;  break;
    case NRAppend: flags = O_WRONLY | O_CREAT | O_APPEND; break;
    case NRFrom:   flags = O_RDONLY; break;
    }

    T2(int, Error) ret = OpenAt(vm->cwd.v, expr.v, O_CLOEXEC | flags, 0644);
    MClean(&expr);
    int fd = ret._1;
    err = ret._2;
    if (err.tab) {
        return enrich(vm, redir->base.range, err);
    }

    switch (redir->direction) {
    case NRTo:     return redirectStdout(vm, fd, redir->cmd);
    case NRAppend: return redirectStdout(vm, fd, redir->cmd);
    case NRFrom:   return redirectStdin(vm, fd, redir->cmd);
    default:       Panicf("unknown redirect: %d", redir->direction);
    }
}

/*
 * Expressions
 */

Error EvalExpr(VM *vm, MemValue *out, NodeExpr expr) {
    Value v = expression(vm, expr);
    Error err = AS(v, Error);
    if (err.tab) {
        return err;
    }
    MSet(out, v);
    return NoError;
}

static bool strIsX(Str s, bool first) {
    return StrEqual(s, S("*")) || (first && StrEqual(s, S("~")));
}

Error EvalWord(VM *vm, MemValue *out, NodeWord w) {
    assert(w.exprs.len);

    bool isXStr = false;
    Bytes buf = ZBytes(vm->zone, 0);
    defer { free(buf.a); }

    Writer wr = MkIface(BytesWriter, &buf);
    for (i32 i = 0; i < w.exprs.len; i++) {
        NodeExpr part = w.exprs.a[i];
        if (part.type == NStr) {
            if (strIsX(part.str->str, i == 0)) {
                isXStr = true;
                TRY(XStrBytesAddEscape(&buf, part.str->str.a[0]));
            } else {
                BytesWrite(&buf, StrToBytes(part.str->str));
            }
            continue;
        }

        Value cur = expression(vm, part);
        Error err = AS(cur, Error);
        if (err.tab) {
            return err;
        }
        defer { VRelease(cur); }
        err = VStrRawWrite(cur, wr);
        if (err.tab) {
            return err;
        }
    }

    MSet(out, isXStr ? MkXStrFromBytes(buf) : MkStrFromBytes(buf));
    buf.a = NULL;
    return NoError;
}

static Value quotedStr(VM *vm, NodeQuotedStr *s) {
    if (s->parts.len == 0) {
        return MkIStrLit("");
    }
    if (s->parts.len == 1) {
        NodeExpr part = s->parts.a[0];
        if (part.type == NStr && !part.str->escaped) {
            return MkStr(vm->zone, part.str->str);
        }
    }

    bool isXStr = false;
    Bytes buf = ZBytes(vm->zone, 24);
    for (i32 i = 0; i < s->parts.len; i++) {
        NodeExpr part = s->parts.a[i];
        if (part.type == NStr) {
            if (part.str->escaped && strIsX(part.str->str, true)) {
                isXStr = true;
                XStrBytesAddEscape(&buf, part.str->str.a[0]);
            } else {
                BytesWrite(&buf, StrToBytes(part.str->str));
            }
            continue;
        }

        Value cur = expression(vm, part);
        defer { VRelease(cur); }
        Error err = AS(cur, Error);
        if (err.tab) {
            free(buf.a);
            return cur;
        }
        err = VStrRawWrite(cur, MkIface(BytesWriter, &buf));
        if (err.tab) {
            free(buf.a);
            return PackIface(err);
        }
    }

    return isXStr ? MkXStrFromBytes(buf) : MkStrFromBytes(buf);
}

static Value binaryGeneric(VM *vm, NodeBinary *binary) {
    Value left = expression(vm, binary->left);
    if (IS(left, Error)) {
        return left;
    }
    Value right = expression(vm, binary->right);
    if (IS(right, Error)) {
        return right;
    }

    BinOperation op = LookupBinOperaton(binary->op, VType(left), VType(right));
    if (!op) {
        defer { VRelease(left); VRelease(right); }
        return PackIface(Errorf(
            "operator",
            "Operator %s is not defined for types %s and %s",
            IDX(ExprOps, binary->op).text,
            VTypeName(left), VTypeName(right)
        ));
    }

    return op(vm->zone, left, right);
}

static Value binary(VM *vm, NodeBinary *binary) {
    switch (binary->op) {
    case ORecover: {
        Value left = expression(vm, binary->left);
        if (IS(left, Error)) {
            FREE(AS(left, Error));
            return expression(vm, binary->right);
        }
        if (VType(left) == VNull) {
            return expression(vm, binary->right);
        }
        return left;
    }

    case OAnd: {
        Value left = expression(vm, binary->left);
        if (IS(left, Error)) {
            return left;
        }
        if (VType(left) != VBool && VType(left) != VNull) {
            Str name = VTypeName(left);
            VRelease(left);
            return PackIface(Errorf(
                "and", "'and' expects both operands to be boolean or null, "
                "but got %q as a left one", name
            ));
        }
        if (!VIsTrue(left)) {
            return left;
        }
        Value right = expression(vm, binary->right);
        if (IS(right, Error)) {
            return right;
        }
        if (VType(right) != VBool && VType(right) != VNull) {
            Str name = VTypeName(right);
            VRelease(right);
            return PackIface(Errorf(
                "and", "'and' expects both operands to be boolean or null, "
                "but got %q as a right one", name
            ));
        }
        return VBoolNullAnd(vm->zone, left, right);
    }

    case OOr: {
        Value left = expression(vm, binary->left);
        if (IS(left, Error)) {
            return left;
        }
        if (VType(left) != VBool && VType(left) != VNull) {
            Str name = VTypeName(left);
            VRelease(left);
            return PackIface(Errorf(
                "or", "'or' expects both operands to be boolean or null, "
                "but got %q as a left one", name
            ));
        }
        if (VIsTrue(left)) {
            return left;
        }
        Value right = expression(vm, binary->right);
        if (IS(right, Error)) {
            return right;
        }
        if (VType(right) != VBool && VType(right) != VNull) {
            Str name = VTypeName(right);
            VRelease(right);
            return PackIface(Errorf(
                "or", "'or' expects both operands to be boolean or null, "
                "but got %q as a right one", name
            ));
        }
        return VBoolNullOr(vm->zone, left, right);
    }

    case OEq: case ONEq: {
        Value left = expression(vm, binary->left);
        if (IS(left, Error)) {
            return left;
        }
        defer { VRelease(left); }

        Value right = expression(vm, binary->right);
        if (IS(right, Error)) {
            return right;
        }
        defer { VRelease(right); }

        return MkBool(
            VEqual(left, right) ^ (binary->op == ONEq)
        );
    }
    case OCmp:
    case OLt: case OLtE:
    case OGt: case OGtE: {
        Value left = expression(vm, binary->left);
        if (IS(left, Error)) {
            return left;
        }
        defer { VRelease(left); }

        Value right = expression(vm, binary->right);
        if (IS(right, Error)) {
            return right;
        }
        defer { VRelease(right); }

        i8 result = VCompare(left, right);
        if (binary->op != OCmp && (result == -2 || result == 2)) {
            return enrichValue(vm, binary->base.range, PackIface(Errorf("cmp",
                "types %s and %s can't be compared", VTypeName(left), VTypeName(right)
            )));
        }
        switch (binary->op) {
        case OCmp: return MkInt(result);
        case OLt:  return MkBool(result < 0);
        case OLtE: return MkBool(result <= 0);
        case OGt:  return MkBool(result > 0);
        case OGtE: return MkBool(result >= 0);
        default:   Panicf("not reachable");
        }
    }
    case OIn: case ONIn: {
        Value element = expression(vm, binary->left);
        if (IS(element, Error)) {
            return element;
        }
        defer { VRelease(element); }

        Value container = expression(vm, binary->right);
        if (IS(container, Error)) {
            return container;
        }
        defer { VRelease(container); }

        Value out = VTypeTab(container)->In(container, element);
        if (binary->op == ONIn) {
            assert(VType(out) == VBool);
            out._bool.b = !out._bool.b;
        }
        return enrichValue(
            vm, binary->base.range, out
        );
    }

    default:
        return enrichValue(
            vm, binary->base.range, binaryGeneric(vm, binary)
        );
    }
}

static Value unary(VM *vm, NodeUnary *unary) {
    Value v = expression(vm, unary->expr);
    if (IS(v, Error)) {
        return v;
    }

    switch (unary->op) {
    case ONot:
        if (VType(v) != VBool && VType(v) != VNull) {
            defer { VRelease(v); }
            return PackIface(enrich(
                vm, unary->base.range,
                Errorf(
                    "unary",
                    "'not' operation can be only applied to booleans, not %s",
                    VTypeName(v)
                )
            ));
        }
        return MkBool(!v._bool.b);
    case OMinus:
    case OPlus:
        i32 sign = unary->op == OPlus ? +1 : -1;

        // TODO: add this operation to a value type tab
        if (VType(v) == VInt) {
            return MkInt(v._int.i * sign);
        } else if (VType(v) == VFloat) {
            return MkFloat(v._float.f * sign);
        } else {
            return PackIface(enrich(
                vm, unary->base.range,
                Errorf(
                    "unary",
                    "+ and - can be only applied to numbers, not %s",
                    VTypeName(v)
                )
            ));
        }
    }
    Panicf("not reachable");
}

static Value list(VM *vm, NodeList *arr) {
    NodeListEntries e = arr->entries;
    Values out = ZValues(vm->zone, 1 + e.len);
    for (i32 i = 0; i < e.len; i++) {
        Value v = expression(vm, e.a[i].value);
        Error err = AS(v, Error);
        if (err.tab) {
            VRelease(MkListFromValues(out));
            return v;
        }
        APPEND_LOCAL(out, v);
    }
    return MkListFromValues(out);
}

static Value map(VM *vm, NodeMap *m) {
    NodeMapEntries e = m->entries;
    MemValue out = { MkMap(vm->zone, e.len) };
    for (i32 i = 0; i < e.len; i++) {
        Value key = expression(vm, e.a[i].key);
        if (AS(key, Error).tab) {
            MClean(&out);
            return key;
        }

        Value value = expression(vm, e.a[i].value);
        if (IS(value, Error)) {
            VRelease(key);
            MClean(&out);
            return value;
        }
        Error err = {};
        MemValuePtr field = VIndexUpdate(vm->zone, &out, key, &err);
        if (err.tab) {
            VRelease(key);
            VRelease(value);
            MClean(&out);
            return PackIface(err);
        }
        MSet(field, value);
    }
    return MTake(&out);
}

static Error pathWalk(VM *vm, NodeSel *sel, Values *prep) {
    for (i32 i = 0; i < sel->sels.len; i++) {
        NodeSelector s = sel->sels.a[i];
        Value cur = {};
        switch (s.type) {
        case NField:
            cur = MkFieldAccessor(vm->zone, s.field->name);
            break;

        case NIndex: {
            Value idx = expression(vm, s.index->index);
            Error err = AS(idx, Error);
            if (err.tab) {
                return err;
            }
            if (VType(idx) == VInt) {
                cur = MkIndexIntAccessor(idx._int.i);
            } else if (VIsStr(idx)) {
                cur = MkFieldAccessor(vm->zone, VStrRef(&idx));
                VRelease(idx);
            } else {
                return Errorf("path", "path index can only be an integer or string");
            }
            break;
        }

        case NSlice: {
            Value begin = s.slice->begin.type ? expression(vm, s.slice->begin) : MkNull;
            Error err = AS(begin, Error);
            TRY(err);
            Value end = s.slice->end.type ? expression(vm, s.slice->end) : MkNull;
            err = AS(end, Error);
            TRY(err);
            cur = MkSliceAccessor(vm->zone, begin, end);
            break;
        }

        case NColon: {
            FmtCmd fmt = AS(s.base->interp, FmtCmd);
            assert(fmt.tab);
            assert(fmt.self);
            cur = FmtCmdToFormatAccessor(fmt);
            break;
        }

        case NAt: {
            FmtCmd fmt = AS(s.base->interp, FmtCmd);
            assert(fmt.tab);
            assert(fmt.self);
            cur = FmtCmdToReFormatAccessor(fmt);
            break;
        }

        default:
            return Errorf(
                "notImplemented", "%s is not implemented", NodeNames[s.type]
            );
        }
        APPEND(*prep, cur);
    }
    return NoError;
}

static Value path(VM *vm, NodeSel *sel) {
    Values prep = ZValues(vm->zone, sel->sels.len);
    Error err = pathWalk(vm, sel, &prep);
    if (err.tab) {
        return PackIface(enrich(vm, sel->base.range, err));
    }
    return MkAccessorFromValues(prep);
}

static Value inlineCmd(VM *vm, NodeCmd cmd) {
    struct {
        ARC1 arc;
        Box  box;
    } *box = NEW(*box);
    box->box = (Box){};
    box->arc = MkARC(true, 1, MkIface(MemValueFreer, &box->box.m));

    Sink savedOut = SinkSaveState(&vm->out);
    defer { SinkRestoreState(&vm->out, &savedOut); }
    vm->out.imp = MkIface(BoxSinkImp, &box->box);
    vm->out.arc = &box->arc.arc;

    Source savedIn = SourceSaveState(&vm->in);
    defer { SourceRestoreState(&vm->in, &savedIn); }
    PUSH(bool, vm->inEnabled) = false;

    Error err = EvalCmd(vm, cmd);
    if (err.tab) {
        SinkDiscard(&vm->out);
        return PackIface(err);
    }
    FREE(SinkFlushln(&vm->out));

    Value result = BoxFinalize(&box->box);
    SinkDiscard(&vm->out);
    err = AS(result, Error);
    if (ErrEq(err, ErrEOF)) {
        FREE(err);
        err = Errorf(
            "cmd", "returned nothing, expected exactly one value or line"
        );
    } else if (ErrEq(err, ErrEnough)) {
        FREE(err);
        err = Errorf(
            "cmd", "returned too many lines, expected exactly one value or line"
        );
    }
    if (err.tab) {
        err = enrich(vm, cmd.base->range, err);
        return PackIface(err);
    }

    return result;
}

static Value listCmd(VM *vm, NodeCmd cmd) {
    struct {
        ARC1 arc;
        Capture c;
    } *out = NEW(*out);
    out->c = (Capture){};
    out->arc = MkARC(true, 1, MkIface(CaptureFreer, &out->c));

    Sink saved = SinkSaveState(&vm->out);
    defer { SinkRestoreState(&vm->out, &saved); }
    vm->out.imp = MkIface(CaptureSinkImp, &out->c);
    vm->out.arc = &out->arc.arc;

    Source savedIn = SourceSaveState(&vm->in);
    defer { SourceRestoreState(&vm->in, &savedIn); }
    PUSH(bool, vm->inEnabled) = false;

    Error err = EvalCmd(vm, cmd);
    FREE(SinkFlushln(&vm->out));
    ExValues list = CaptureClose(&out->c);
    defer { MCleanAll(E2Ms(list)); }
    if (err.tab) {
        return enrichValue(vm, cmd.base->range, PackIface(err));
    }

    return ExIterListTake(
        vm->zone, list, ExIterBegin(list), ExIterLast(list)
    );
}

static Value expression(VM *vm, NodeExpr expr) {
    switch (expr.type) {
    case NStr:       return MkStr(vm->zone, expr.str->str);
    case NQuotedStr: return quotedStr(vm, expr.quotedStr);
    case NVar: {
        VarRef var = FollowVarLoc(vm, expr.var->base.interp);
        if (var.mu) NSyncMuRLock(var.mu);
        Value out = VReference(var.mem->v);
        if (var.mu) NSyncMuRUnlock(var.mu);
        return out;
    }
    case NNum: {
        Value *ready = CAST(expr.base->interp, ValueTI);
        if (ready) {
            return VBorrow(*ready);
        }
        if (expr.num->fp) {
            return MkFloat(expr.num->whole + expr.num->frac);
        } else {
            return MkInt(expr.num->whole);
        }
    }

    case NBool:      return MkBool(expr.bool_->value);
    case NNil:       return MkNull;
    case NInlineExpr:return expression(vm, expr.inlineExpr->expr);
    case NInlineCmd: return inlineCmd(vm, expr.inlineCmd->cmd);
    case NList:      return list(vm, expr.list);
    case NListCmd:   return listCmd(vm, expr.listCmd->cmd);
    case NBinary:    return binary(vm, expr.binary);
    case NUnary:     return unary(vm, expr.unary);
    case NMap:       return map(vm, expr.map);
    case NPath:      return MkIdentityAccessor();
    case NSel:
        return expr.sel->path ? path(vm, expr.sel) : selRead(vm, expr.sel);
    case NWord: {
        MemValue mem = {};
        Error err = EvalWord(vm, &mem, *expr.word);
        if (err.tab) {
            return PackIface(err);
        }
        return mem.v;
    }
    default: {
        Panicf("expression: Node%s is not implemented",
            NodeNames[expr.type]);
    }}
}

/*
 * Selectors and variables
 */

static Value vCallStack1(
    VM *vm,
    SourceRange loc,
    Error func(void *self, VM *vm, i32 inLen),
    void *self,
    Value CONSUME in
) {
    VMArgsSave(vm, 1);

    vm->argstack.a[0].v = in;
    Error err = func(self, vm, 1);
    if (err.tab) {
        return PackIface(enrich(vm, loc, err));
    }
    defer { VMArgsRestore(vm); }
    return MTake(&vm->argstack.a[0]);
}

static Value colon(VM *vm, CONSUME Value in, NodeColon *c) {
    FmtCmd fmt = AS(c->base.interp, FmtCmd);
    assert(fmt.tab);
    return vCallStack1(vm, c->base.range, fmt.tab->From, fmt.self, in);
}

static Value at(VM *vm, CONSUME Value in, NodeAt *node) {
    FmtCmd fmt = AS(node->base.interp, FmtCmd);
    assert(fmt.tab);
    return vCallStack1(vm, node->base.range, fmt.tab->To, fmt.self, in);
}

static Value convert(VM *vm, CONSUME Value in, NodeConvert *node) {
    FmtCmd fmt = AS(node->base.interp, FmtCmd);
    assert(fmt.tab);
    return vCallStack1(vm, node->base.range, fmt.tab->From, fmt.self, in);
}

static Value getFieldName(VM *vm, NodeField *node) {
    if (unlikely(!node->base.interp.tab)) {
        ARENA_NEW(vm->global->codeArena, Value, tmp) {};
        *tmp = MkStr(vm->zone, node->name);
        tmp->borrow = true; // prevent cleanup
        node->base.interp = MkSIface(ValueTI, tmp);
    }

    Value *f = CAST(node->base.interp, ValueTI);
    return *f;
}

static Value index_(VM *vm, CONSUME Value in, NodeIndex *node) {
    Value idx = expression(vm, node->index);
    if (IS(idx, Error)) {
        return idx;
    }

    defer { VRelease(idx); }
    return enrichValue(vm, node->base.range, VIndex(in, idx));
}

static Value slice(VM *vm, CONSUME Value in, NodeSlice *slice) {
    Value begin = slice->begin.type ? expression(vm, slice->begin) : MkInt(0);
    if (IS(begin, Error)) {
        return begin;
    }

    Value end = slice->end.type ? expression(vm, slice->end) : MkInt(VLen(in));
    if (IS(end, Error)) {
        return end;
    }

    return VTypeTab(in)->Slice(in, begin, end);
}

static Value selRead(VM *vm, NodeSel *sel) {
    Value    value = MkNull;
    NSyncMu *lock  = NULL;
    defer { if (lock) NSyncMuRUnlock(lock); };

    bool baseIsBorrowed = false;

    if (sel->expr.type != NVar) {
        value = expression(vm, sel->expr);
    } else {
        VarRef var = FollowVarLoc(vm, sel->expr.var->base.interp);
        lock = var.mu;

        if (lock) NSyncMuRLock(lock);
        baseIsBorrowed = var.mem->v.borrow;
        value = VBorrow(var.mem->v);
    }
    if (IS(value, Error)) {
        return value;
    }

    for (i32 i = 0; i < sel->sels.len; i++) {
        NodeSelector selector = sel->sels.a[i];
        switch (selector.type) {
        case NField:
            value = VIndex(value, getFieldName(vm, selector.field));
            break;
        case NIndex:
            value = index_(vm, value, selector.index);
            break;
        case NSlice:
            value = slice(vm, value, selector.slice);
            break;
        case NColon:
            // TODO: if colon is not a builtin, VReference&unlock
            value = colon(vm, value, selector.colon);
            break;
        case NAt:
            value = at(vm, value, selector.at);
            break;
        case NPathSel: {
            if (lock && value.borrow) {
                value = VReference(value);
                NSyncMuRUnlock(lock);
                lock = NULL;
            }
            Value path = expression(vm, NodeVarToExpr(&selector.pathSel->path));
            if (AS(path, Error).tab) {
                return path;
            }
            value = VFollow(vm, value, path);
            break;
        }
        case NAppend:
            // TODO: move this check out of eval to pass
            return PackIface(Errorf(
                "append", "Append [] should be used only in assigns"
            ));
        default:
            Panicf("selector: Node%s is not implemented", NodeNames[selector.type]);
        }

        if (IS(value, Error)) {
            return enrichValue(vm, selector.base->range, value);
        }
    }

    if (value.borrow && !baseIsBorrowed) {
        value = VReference(value);
    }
    return value;
}

/*
 * selUpdate mini stack machine
 */
enum {
    // operations have the following parameters passed over vm->argstack
    SEL_AT,    // SourceRange, MemValue* for result, FmtCmd, Value for input
    SEL_COLON, // SourceRange, MemValue* for result, FmtCmd, Value for input
    SEL_SLICE, // SourceRange, MemValue* for result, begin, end, Value for input
    SEL_INDEX, // SourceRange, MemValue* for result, index, Value for input

    SEL_MEMVALUE,
};

static MemValue *selUpdateIndex(
    VM *vm, SourceRange range, Error *err,
    MemValue *cur, Value CONSUME index
) {
    ValueTypeTab *tab = VTypeTab(cur->v);
    if (VTabHasIndexUpdate(tab)) {
        return tab->IndexUpdate(vm->zone, cur, index, err);
    }

    Value save  = tab->Index(MBorrow(cur), index);
    *err = AS(save, Error);
    if (err->tab) {
        VRelease(index);
        return cur;
    }
    VMArgsPush(vm, save);
    VMArgsPush(vm, index);
    VMArgsPush(vm, (Value){.staticPtr = {
        .hdr = VTPlainHdr(VSavedSelector),
        .data = SEL_MEMVALUE,
        .ptr = cur,
    }});
    VMArgsPush(vm, (Value){.sourceRange = {
        .hdr = VTPlainHdr(VSavedSelector),
        .data = SEL_INDEX,
        .range = range,
    }});
    return &REV(vm->argstack, 3);
}

static MemValue *selUpdateSlice(
    VM *vm, SourceRange range, Error *err,
    MemValue *cur, Value CONSUME begin, Value CONSUME end
) {
    Value save  = VTypeTab(cur->v)->Slice(
        MBorrow(cur), begin, end
    );
    *err = AS(save, Error);
    if (err->tab) {
        VRelease(begin);
        VRelease(end);
        return cur;
    }
    VMArgsPush(vm, save);
    VMArgsPush(vm, end);
    VMArgsPush(vm, begin);
    VMArgsPush(vm, (Value){.staticPtr = {
        .hdr = VTPlainHdr(VSavedSelector),
        .data = SEL_MEMVALUE,
        .ptr = cur,
    }});
    VMArgsPush(vm, (Value){.sourceRange = {
        .hdr = VTPlainHdr(VSavedSelector),
        .data = SEL_SLICE,
        .range = range,
    }});
    return &REV(vm->argstack, 4);
}

static MemValue *selUpdateColon(
    VM *vm, SourceRange range, Error *err, MemValue *cur, FmtCmd fmt
) {
    Value save = vCallStack1(
        vm, range, fmt.tab->From, fmt.self, MTake(cur)
    );
    *err = AS(save, Error);
    if (err->tab) {
        return cur;
    }
    VMArgsPush(vm, save);
    VMArgsPush(vm, PackIface(fmt));
    VMArgsPush(vm, (Value){.staticPtr = {
        .hdr = VTPlainHdr(VSavedSelector),
        .data = SEL_MEMVALUE,
        .ptr = cur,
    }});
    VMArgsPush(vm, (Value){.sourceRange = {
        .hdr = VTPlainHdr(VSavedSelector),
        .data = SEL_AT,
        .range = range,
    }});
    return &REV(vm->argstack, 3);
}

static MemValue *selUpdateAt(
    VM *vm, SourceRange range, Error *err, MemValue *cur, FmtCmd fmt
) {
    Value save = vCallStack1(
        vm, range, fmt.tab->To, fmt.self, MTake(cur)
    );
    *err = AS(save, Error);
    if (err->tab) {
        return cur;
    }
    VMArgsPush(vm, save);
    VMArgsPush(vm, PackIface(fmt));
    VMArgsPush(vm, (Value){.staticPtr = {
        .hdr = VTPlainHdr(VSavedSelector),
        .data = SEL_MEMVALUE,
        .ptr = cur,
    }});
    VMArgsPush(vm, (Value){.sourceRange = {
        .hdr = VTPlainHdr(VSavedSelector),
        .data = SEL_COLON,
        .range = range,
    }});
    return &REV(vm->argstack, 3);
}

static MemValue *selUpdatePath(
    VM *vm, SourceRange range, Error *err, MemValue *cur, Value CONSUME path
) {
    defer { VRelease(path); }

    switch (VType(path)) {
    case VIndexIntAccessor: {
        isize index = ISIZE(path._int.i);
        return selUpdateIndex(vm, range, err, cur, MkInt(index));
    }
    case VFieldAccessor: {
        Value name = MkStr(vm->zone, VSmallStrRef(&path));
        return selUpdateIndex(vm, range, err, cur, name);
    }
    case VSliceAccessor: {
        Stored *s = VStored(path);
        Value begin = MBorrow(&s->a[0]);
        Value end = MBorrow(&s->a[1]);
        return selUpdateSlice(vm, range, err, cur, begin, end);
    }
    case VFormatAccessor: {
        FmtCmd fmt = FormatAccessorToFmtCmd(path);
        if (!fmt.tab) {
            *err = Errorf("selector", "bad :fmt accessor");
            return NULL;
        }
        return selUpdateColon(vm, range, err, cur, fmt);
    }
    case VReFormatAccessor: {
        FmtCmd fmt = FormatAccessorToFmtCmd(path);
        if (!fmt.tab) {
            *err = Errorf("selector", "bad @fmt accessor");
            return NULL;
        }
        return selUpdateAt(vm, range, err, cur, fmt);
    }
    case VAccessor: {
        if (path.tag == VTPlain) {
            return cur;
        }
        Stored *s = path.ref.ptr;
        for (i32 i = 0; i < path.ref.data; i++) {
            cur = selUpdatePath(vm, range, err, cur, MBorrow(&s->a[i]));
            if (err->tab) {
                return cur;
            }
        }
        return cur;
    }
    default:
        *err = Errorf("selector", "%s is not an accessor", VTypeName(path));
    }
    return NULL;
}

static Error selUpdate(
    VM *vm, enum ExprOperator mutOp, NodeSel *sel, CONSUME Value right
) {
    i32s preEvaluate = MUST_CAST(sel->base.interp, SelCacheTI)->preEvaluate;
    VMArgsSave(vm, preEvaluate.len);
    defer { VMArgsRestore(vm); }

    for (i32 i = 0; i < preEvaluate.len; i++) {
        NodeSelector current = IDX(sel->sels, IDX(preEvaluate, i));
        if (current.type == NIndex) {
            Value computed = expression(vm, current.index->index);
            if (IS(computed, Error)) {
                return AS(computed, Error);
            }
            vm->argstack.a[i].v = computed;
        } else if (current.type == NSlice) {
            NodeSlice *slice = current.slice;
            Value begin = slice->begin.type ? expression(vm, slice->begin) : MkNull;
            if (IS(begin, Error)) {
                return AS(begin, Error);
            }
            Value end = slice->end.type ? expression(vm, slice->end) : MkNull;
            if (IS(begin, Error)) {
                return AS(begin, Error);
            }
            vm->argstack.a[i + 0].v = begin;
            vm->argstack.a[i + 1].v = end;
            i++;
        } else if (current.type == NPathSel) {
            NodePathSel *path = current.pathSel;
            Value computed = expression(vm, NodeVarToExpr(&path->path));
            if (IS(computed, Error)) {
                return AS(computed, Error);
            }
            vm->argstack.a[i].v = computed;
        } else {
            Panicf("not reachable");
        }
    }

    assert(sel->expr.type == NVar);
    VarRef var = FollowVarLoc(vm, sel->expr.var->base.interp);
    defer { if (var.mu) NSyncMuUnlock(var.mu); };
    if (var.mu) NSyncMuLock(var.mu);

    MemValue *cur = var.mem;
    i32 indexPos = 0;
    for (i32 i = 0; i < sel->sels.len; i++) {
        NodeSelector s = sel->sels.a[i];
        assert(cur != NULL);

        Error err = {};
        switch (s.type) {
        case NField:
            cur = selUpdateIndex(
                vm, s.field->base.range, &err, cur, getFieldName(vm, s.field)
            );
            break;

        case NIndex:
            cur = selUpdateIndex(
                vm, s.index->base.range, &err, cur, MTake(&vm->argstack.a[indexPos])
            );
            indexPos++;
            break;

        case NSlice: {
            Value begin = MTake(&IDX(vm->argstack, indexPos + 0));
            Value end   = MTake(&IDX(vm->argstack, indexPos + 1));
            cur = selUpdateSlice(
                vm, s.slice->base.range, &err,
                cur, begin, end
            );
            indexPos += 2;
            break;
        }

        case NColon: {
            FmtCmd fmt = AS(s.colon->base.interp, FmtCmd);
            cur = selUpdateColon(vm, s.colon->base.range, &err, cur, fmt);
            break;
        }

        case NAt: {
            FmtCmd fmt = AS(s.colon->base.interp, FmtCmd);
            cur = selUpdateAt(vm, s.at->base.range, &err, cur, fmt);
            break;
        }

        case NAppend:
            cur = VTypeTab(cur->v)->Append(vm->zone, cur, &err);
            break;

        case NPathSel: {
            Value path = MTake(&IDX(vm->argstack, indexPos));
            indexPos++;
            cur = selUpdatePath(vm, s.pathSel->base.range, &err, cur, path);
            break;
        }

        default:
            err = Errorf(
                "notImplemented", "update: Node%s is not implemented", NodeNames[s.type]
            );
            break;
        }

        if (err.tab) {
            VRelease(right);
            return enrich(vm, s.base->range, err);
        }
    }

    Error err = applyMutOperation(vm, mutOp, cur, right);
    if (err.tab) {
        return enrich(vm, sel->base.range, err);
    }

    while (vm->argstack.len > 0) {
        if (VType(LAST(vm->argstack).v) != VSavedSelector) {
            break;
        }
        Value top = VMArgsPop(vm, 0);
        switch (top.sourceRange.data) {
        case SEL_INDEX: {
            SourceRange range = top.sourceRange.range;
            MemValue *m = VMArgsPop(vm, 0).staticPtr.ptr;
            Value index = VMArgsPop(vm, 0);
            Value newValue = VMArgsPop(vm, 0);
            defer { VRelease(index); }

            Value slice = MTake(m);
            Value result = VTypeTab(slice)->IndexSet(
                vm->zone, slice, index, newValue
            );
            if (IS(result, Error)) {
                return enrich(vm, range, AS(result, Error));
            }
            MSet(m, result);
            break;
        }
        case SEL_SLICE: {
            SourceRange range = top.sourceRange.range;
            MemValue *m = VMArgsPop(vm, 0).staticPtr.ptr;
            Value begin = VMArgsPop(vm, 0);
            Value end = VMArgsPop(vm, 0);
            Value newList = VMArgsPop(vm, 0);
            defer { VRelease(begin); VRelease(end); }

            Value slice = MTake(m);
            Value result = VTypeTab(slice)->SliceSet(
                vm->zone, slice, begin, end, newList
            );
            if (IS(result, Error)) {
                return enrich(vm, range, AS(result, Error));
            }
            MSet(m, result);
            break;
        }
        case SEL_AT: {
            SourceRange range = top.sourceRange.range;
            MemValue *m = VMArgsPop(vm, 0).staticPtr.ptr;
            FmtCmd fmt = AS(VMArgsPop(vm, 0), FmtCmd);
            Value saved = VMArgsPop(vm, 0);
            Value rev = vCallStack1(vm, range, fmt.tab->To, fmt.self, saved);
            if (IS(rev, Error)) {
                return enrich(vm, range, AS(rev, Error));
            }
            MSet(m, rev);
            break;
        }
        case SEL_COLON: {
            SourceRange range = top.sourceRange.range;
            MemValue *m = VMArgsPop(vm, 0).staticPtr.ptr;
            FmtCmd fmt = AS(VMArgsPop(vm, 0), FmtCmd);
            Value saved = VMArgsPop(vm, 0);
            Value rev = vCallStack1(vm, range, fmt.tab->From, fmt.self, saved);
            if (IS(rev, Error)) {
                return enrich(vm, range, AS(rev, Error));
            }
            MSet(m, rev);
            break;
        }
        }
    }

    assert(vm->argstack.len == preEvaluate.len);
    return NoError;
}


static Error nodeCmdRun(void *self, VM *vm) {
    NodeCmd *cmd = self;
    Error err = {};
    {
        PUSH(bool, vm->inEnabled) = false;
        err = ErrSkip(EvalCmd(vm, *cmd), MkReturn);
    }
    return VMLeaveDefers(vm, err);
}

IMPLEMENT_CUSTOM(Cmd, NodeCmdCmd, NodeCmd)
    .selfTI = &NodeTI,
    .Run = nodeCmdRun,
END_IMPLEMENT

void *coProcThread(void *voidArg) {
    SCoProc *s = voidArg;
    ThisThread = &s->tc;

    ThreadSetName(S("coproc"));

    VM *vm = &s->vm;

    VMEnter(vm, 0);
    VMArgsSave(vm, 0);
    Error err = VCall(vm, s->func.v);
    err = JOIN_ERRORS(
        VMLeaveDefers(vm, err),
        SinkFlushln(&vm->out),
        SinkFlushln(&vm->err)
    );
    FinalizeSink(&vm->out);
    FinalizeSink(&vm->err);

    ThreadControlDone(ThisThread);
    if (err.tab) {
        EPrintf("coproc failed: %w\n", err);
        FREE(err);
    }

    VCoProcFreerDec.Free(s);

    return NULL;
}

static Error spawnModCmd(void *self, VM *vm) {
    SpawnMod *mod = self;
    Value func = MkWrapCmd(vm, PackIface(mod->cmd), mod->location);
    TRY(AS(func, Error));

    Value input;
    SrcImp inputImp;
    ARC *inputFreer;
    if (vm->inEnabled) {
        input = (Value){};
        inputImp = vm->in.imp;
        inputFreer = ARCClone(vm->in.arc);
    } else {
        struct PipeARCs inPipe = mkValuePipe();
        input = WrapSink(vm->zone, inPipe.write, inPipe.writeFreer, inPipe.writeCloser);
        inputImp = inPipe.read;
        inputFreer = inPipe.readFreer;
    }

    struct PipeARCs output = mkValuePipe();
    Value cp = MkCoProc(
        vm,
        func,
        input,
        WrapSource(vm->zone, output.read, output.readFreer, output.readCloser)
    );
    if (IS(cp, Error)) {
        ARCFree(inputFreer);
        ARCFree(output.writeFreer);
        return AS(cp, Error);
    }
    SCoProc *coproc = (void *)VStored(cp);
    coproc->vm.in.imp = inputImp;
    coproc->vm.in.arc = inputFreer;
    coproc->vm.out.imp = output.write;
    coproc->vm.out.arc = output.writeFreer;
    coproc->vm.err.imp = vm->err.imp;
    coproc->vm.err.arc = ARCClone(vm->err.arc);
    coproc->vm.background = true;

    // One reference is used by the thread itself
    Value result = VReference(cp);

    pthread_attr_t attr;
    i32 code = pthread_attr_init(&attr);
    if (code) goto cantInit;

    code = pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    if (code) goto cantThread;

    code = pthread_create(&coproc->tc.tid, &attr, coProcThread, coproc);
    if (code) goto cantThread;

    return SinkPut(&vm->out, result);

cantThread:
    pthread_attr_destroy(&attr);
cantInit:
    VRelease(result);
    VRelease(cp);
    return Errorf("pipe", "can't create a thread: %v", ErrNo(code));
}

static Error helpModCmd(void *self, VM *vm) {
    defer { VMArgsRestore(vm); }

    HelpMod *mod = self;
    if (!mod->cmd.tab->Doc) {
        return Errorf("help", "command doesn't have help");
    }

    return SinkPutDoc(&vm->out, (Doc){ mod->cmd.tab->Doc, mod->cmd.self });
}

static Error holdModCmd(void *self, VM *vm) {
    HoldErrMod *mod = self;

    struct {
        ARC1 arc;
        Capture c;
    } *buf = NEW(*buf);
    buf->c = (Capture){};
    buf->arc = MkARC(true, 1, MkIface(CaptureFreer, &buf->c));

    Error err = {};
    ExValues output = {};
    defer { MCleanAll(E2Ms(output)); }
    {
        Sink savedOut = SinkSaveState(&vm->out);
        Sink savedErr = SinkSaveState(&vm->err);
        defer {
            SinkRestoreState(&vm->out, &savedOut);
            SinkRestoreState(&vm->err, &savedErr);
        }
        vm->out.imp = MkIface(CaptureSinkImp, &buf->c);
        vm->err.imp = MkIface(CaptureSinkImp, &buf->c);
        vm->out.arc = &buf->arc.arc;
        vm->err.arc = ARCClone(&buf->arc.arc);

        err = ICALL(mod->cmd, Run, vm);
        FREE(SinkFlushln(&vm->out));
        FREE(SinkFlushln(&vm->err));
        output = CaptureClose(&buf->c);
    }
    if (!err.tab) {
        return NoError;
    }

    for (i32 i = 0; i < output.len; i++) {
        if (VType(output.a[i].v) == VExpand) {
            i++;
            TRY(SinkPutBatch(&vm->err, IDX(output, i).v));
        } else {
            TRY(SinkPut(&vm->err, IDX(output, i).v));
        }
        IDX(output, i) = (MemValue){};
    }
    return err;
}

static Error holdErrModCmd(void *self, VM *vm) {
    HoldErrMod *mod = self;

    struct {
        ARC1 arc;
        Capture c;
    } *buf = NEW(*buf);
    buf->c = (Capture){};
    buf->arc = MkARC(true, 1, MkIface(CaptureFreer, &buf->c));

    Error err = {};
    ExValues output = {};
    defer { MCleanAll(E2Ms(output)); }
    {
        Sink saved = SinkSaveState(&vm->err);
        defer { SinkRestoreState(&vm->err, &saved); }
        vm->err.imp = MkIface(CaptureSinkImp, &buf->c);
        vm->err.arc = &buf->arc.arc;

        err = ICALL(mod->cmd, Run, vm);
        FREE(SinkFlushln(&vm->err));
        output = CaptureClose(&buf->c);
    }
    if (!err.tab) {
        return NoError;
    }

    for (i32 i = 0; i < output.len; i++) {
        if (VType(output.a[i].v) == VExpand) {
            i++;
            TRY(SinkPutBatch(&vm->err, IDX(output, i).v));
        } else {
            TRY(SinkPut(&vm->err, IDX(output, i).v));
        }
        IDX(output, i) = (MemValue){};
    }
    return err;
}


static Error ignoreModCmd(void *self, VM *vm) {
    IgnoreMod *mod = self;

    Sink saved = SinkSaveState(&vm->out);
    defer { SinkRestoreState(&vm->out, &saved); }

    Error err = ICALL(mod->cmd, Run, vm);
    FREE(err);
    SinkDiscard(&vm->out);
    return NoError;
}

static Error mergeModCmd(void *self, VM *vm) {
    MergeMod *mod = self;

    Sink saved = SinkSaveState(&vm->err);
    defer { SinkRestoreState(&vm->err, &saved); }
    vm->err.imp = vm->out.imp;
    vm->err.arc = ARCClone(vm->out.arc);

    return JOIN_ERRORS(
        ICALL(mod->cmd, Run, vm),
        SinkFlushln(&vm->err)
    );
}

static Error muteModCmd(void *self, VM *vm) {
    MuteMod *mod = self;

    Sink savedOut = SinkSaveState(&vm->out);
    Sink savedErr = SinkSaveState(&vm->err);
    defer {
        SinkRestoreState(&vm->out, &savedOut);
        SinkRestoreState(&vm->err, &savedErr);
    }

    Error err = ICALL(mod->cmd, Run, vm);
    SinkDiscard(&vm->out);
    SinkDiscard(&vm->err);
    return err;
}

static Error noErrModCmd(void *self, VM *vm) {
    MuteMod *mod = self;

    Sink savedErr = SinkSaveState(&vm->err);
    defer { SinkRestoreState(&vm->err, &savedErr); }

    Error err = ICALL(mod->cmd, Run, vm);
    SinkDiscard(&vm->err);
    return err;
}

static Error noOutModCmd(void *self, VM *vm) {
    MuteMod *mod = self;

    Sink savedOut = SinkSaveState(&vm->out);
    defer { SinkRestoreState(&vm->out, &savedOut); }

    Error err = ICALL(mod->cmd, Run, vm);
    SinkDiscard(&vm->out);
    return err;
}

static Error timeModCmd(void *self, VM *vm) {
    TimeMod *mod = self;

    VMStat vmBefore = vm->stat;
    ThreadUsage threadBefore = ThreadGetUsage();
    monotonic start = NOW();

    Error err = ICALL(mod->cmd, Run, vm);

    duration spent = SINCE(start);
    ThreadUsage threadAfter = ThreadGetUsage();

    duration userCPU =
        vm->stat.userCPU - vmBefore.userCPU
        +
        threadAfter.userCPU - threadBefore.userCPU;
    duration systemCPU =
        vm->stat.systemCPU - vmBefore.systemCPU
        +
        threadAfter.systemCPU - threadAfter.systemCPU;

    MemValue out = { MkMap(vm->zone, 4) };
    MMapSet(
        vm->zone, &out, MkIStrLit("real"), MkDuration(spent)
    );
    MMapSet(
        vm->zone, &out, MkIStrLit("userCPU"), MkDuration(userCPU)
    );
    MMapSet(
        vm->zone, &out, MkIStrLit("systemCPU"), MkDuration(systemCPU)
    );
    MMapSet(
        vm->zone, &out, MkIStrLit("execs"), MkInt(vm->stat.extExecs - vmBefore.extExecs)
    );

    return ErrJoin(err, SinkPut(&vm->out, out.v));
}


static Error toErrModCmd(void *self, VM *vm) {
    MuteMod *mod = self;

    Sink savedOut = SinkSaveState(&vm->out);
    defer { SinkRestoreState(&vm->out, &savedOut); }
    vm->out.imp = vm->err.imp;
    vm->out.arc = ARCClone(vm->err.arc);

    return ERR_JOIN(
        ICALL(mod->cmd, Run, vm),
        SinkFlushln(&vm->err)
    );
}

static Error tryModCmd(void *self, VM *vm) {
    TryMod *mod = self;
    Error err = ICALL(mod->cmd, Run, vm);
    return SinkPut(&vm->out, ErrorToValue(vm, err));
}

static Error okModCmd(void *self, VM *vm) {
    OKMod *mod = self;

    bool result;

    {
        Sink savedOut = SinkSaveState(&vm->out);
        Sink savedErr = SinkSaveState(&vm->err);
        defer {
            SinkRestoreState(&vm->out, &savedOut);
            SinkRestoreState(&vm->err, &savedErr);
        }

        Error err = ICALL(mod->cmd, Run, vm);
        SinkDiscard(&vm->out);
        SinkDiscard(&vm->err);

        result = err.tab == NULL;

        if (err.tab) {
            FREE(err);
        }
    }
    return SinkPut(&vm->out, MkBool(result));
}

static Error failsModCmd(void *self, VM *vm) {
    FailsMod *mod = self;

    bool result;
    {
        Sink savedOut = SinkSaveState(&vm->out);
        Sink savedErr = SinkSaveState(&vm->err);
        defer {
            SinkRestoreState(&vm->out, &savedOut);
            SinkRestoreState(&vm->err, &savedErr);
        }

        Error err = ICALL(mod->cmd, Run, vm);
        SinkDiscard(&vm->out);
        SinkDiscard(&vm->err);

        result = err.tab != NULL;

        if (err.tab) {
            FREE(err);
        }
    }
    return SinkPut(&vm->out, MkBool(result));
}

IMPLEMENT(Cmd, SpawnMod)
    .Run = spawnModCmd,
END_IMPLEMENT
IMPLEMENT(Cmd, HelpMod)
    .Run = helpModCmd,
END_IMPLEMENT
IMPLEMENT(Cmd, HoldMod)
    .Run = holdModCmd,
END_IMPLEMENT
IMPLEMENT(Cmd, HoldErrMod)
    .Run = holdErrModCmd,
END_IMPLEMENT
IMPLEMENT(Cmd, IgnoreMod)
    .Run = ignoreModCmd,
END_IMPLEMENT
IMPLEMENT(Cmd, MergeMod)
    .Run = mergeModCmd,
END_IMPLEMENT
IMPLEMENT(Cmd, MuteMod)
    .Run = muteModCmd,
END_IMPLEMENT
IMPLEMENT(Cmd, NoErrMod)
    .Run = noErrModCmd,
END_IMPLEMENT
IMPLEMENT(Cmd, NoOutMod)
    .Run = noOutModCmd,
END_IMPLEMENT
IMPLEMENT(Cmd, TimeMod)
    .Run = timeModCmd,
END_IMPLEMENT
IMPLEMENT(Cmd, ToErrMod)
    .Run = toErrModCmd,
END_IMPLEMENT
IMPLEMENT(Cmd, TryMod)
    .Run = tryModCmd,
END_IMPLEMENT
IMPLEMENT(Cmd, OKMod)
    .Run = okModCmd,
END_IMPLEMENT
IMPLEMENT(Cmd, FailsMod)
    .Run = failsModCmd,
END_IMPLEMENT

