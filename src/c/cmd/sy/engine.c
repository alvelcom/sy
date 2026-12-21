// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <string.h>

#include "core/buffered_io.h"
#include "core/bytes.h"
#include "core/defer.h"
#include "core/fs.h"
#include "core/reflection.h"

#include "ast/printer.h"
#include "asteval/eval.h"
#include "builtin/builtin.h"
#include "richtext/doc.h"
#include "vm/value.h"
#include "vm/type_error.h"

#include "cmd/sy/engine.h"

TYPE_INFO(Runtime);


static SourceRange reserveSourceRange(SourcePos *lastPos, isize srcLen) {
    i32 len = I32(srcLen + 1);
    SourcePos pos = *lastPos;
    if (__builtin_add_overflow(pos, ROUNDUP(16, len), lastPos)) {
        Panicf("can't load more than 2GB of source files");
    }
    return (SourceRange){ pos, pos + len };
}

typedef T2(SourceFilePtr, Error) T2FileError;

T2(SourceFilePtr, Error) Load(
    Loader *l, Str name, Str scriptName, SourceErrors *errs
);

static T2FileError ReadSourceFile(Str name, SourcePos *lastPos) {
    Arena *a = NewArena();
    ZStr path = StrCopyNull(a, name);

    TxTar *txtar = OpenTxTar(path.a);
    if (!txtar) {
        FreeArena(a);
        return (T2FileError){
            NULL,
            Errorf("loader", "can't open %q", name)
        };
    }
    defer { TxTarFree(txtar); }

    Str src = TxTarPreamble(txtar);
    ARENA_NEW(a, SourceFile, sf) {
        .arena = a, 
        .name = path,
        .path = path,
        .state = SFNew,
        .src = StrCopy(a, src),
        .srcRange = reserveSourceRange(lastPos, src.len),
    };
    return (T2FileError){ sf };
}

static SourceFile *NewSourceFileFromStr(Str src, SourcePos *lastPos) {
    Arena *a = NewArena();

    struct timespec now;
    struct tm out = {};
    clock_gettime(CLOCK_REALTIME, &now);
    localtime_r(&now.tv_sec, &out);

    ARENA_NEW(a, SourceFile, sf) {
        .arena = a, 
        .name = APrintf(a, "%02d:%02d:%02d", out.tm_hour, out.tm_min, out.tm_sec),
        .path = ReplPath,
        .state = SFNew,
        .src = StrCopy(a, src),
        .srcRange = reserveSourceRange(lastPos, src.len),
    };

    return sf;
}

static bool SFParse(Frame *global, SourceFile *sf, SourceErrors *errs) {
    SourcePos pos = sf->srcRange.begin;
    sf->lexems = Lexer(sf->arena, sf->src, pos, errs);
    if (errs->len > 0) {
        sf->state = SFError;
        return false;
    }
    if (sf->path.a == ReplPath.a) {
        sf->stmts = SyREPLParse(sf->arena, sf->src, sf->lexems, pos, errs);
    } else {
        sf->file = SyParse(sf->arena, sf->src, sf->lexems, pos, errs);
        if (sf->file != NULL) {
            sf->stmts = sf->file->stmts;
        }
    }
    if (errs->len > 0) {
        sf->state = SFError;
        return false;
    }

    for (i32 i = 0; i < sf->stmts.len; i++) {
        auto item = sf->stmts.a[i];
        if (item.type != NImport) {
            break;
        }

        APPEND_ARENA(sf->arena, sf->imports, item.import->name);
    }

    /*
    for (i32 i = 0; i < sf->stmts.len; i++) {
        NodeStmt stmt = sf->stmts.a[i];
        //NodeRangePrinter(stmt._node, StdErr);
        Printf("+ %#v\n", MkIface(NodeFormatter, &stmt._node));
    }
    */

    if (!sf->scope) {
        Str importName = PathBasename(sf->name, S(".sy"));
        ARENA_NEW(sf->arena, Scope, s) {
            .type = STGlobal,
            .name = sf->name,
            .scriptName = sf->scriptName,
            .frame = global,
            .router.default_ = MkIface(CmdRouterCmd, &Builtins),
            .export.name = importName,
            .export.imported = sf->scriptName.len == 0,
        };
        sf->scope = s;
    }

    sf->state = SFParsed;
    return true;
}

static bool SFScope(Frame *global, VM *vm, SourceFile *sf, SourceErrors *errs) {
    assert(sf->state == SFParsed);

    ScopePass(sf->arena, vm, sf->scope, errs, sf->stmts, sf->file);
    if (errs->len) {
        sf->state = SFError;
        return false;
    }

    GlobalGrowVars(vm->global, global->numLocalVars);
    sf->state = SFScoped;
    return true;
}

static Error SFInit(VM *vm, SourceFile *sf) {
    assert(sf->state == SFScoped);
        
    for (i32 i = 0; i < sf->stmts.len; i++) {
        NodeStmt stmt = sf->stmts.a[i];

        Error err = EvalStmt(vm, stmt);
        if (err.tab) {
            sf->state = SFError;
            return err;
        }
    }

    sf->state = SFReady;
    return NoError;
}

static T2(SourceFilePtr, Error) load(
    Loader *l, SourceFile *sf, Scope *customScope, SourceErrors *errs
) {
    if (customScope) {
        sf->scope = customScope;
    }
    if (!SFParse(&l->global, sf, errs)) {
        APPEND(l->ready, sf);
        return (T2FileError){ sf, ErrSyntax };
    }

    for (i32 i = 0; i < sf->imports.len; i++) {
        Str import = sf->imports.a[i];
        Str file = APrintf(sf->arena, "%s.sy", import);

        T2FileError dep = Load(l, file, EmptyStr, errs);
        if (dep._2.tab || dep._1->state != SFReady) {
            sf->state = SFError;
            APPEND(l->ready, sf);
            return (T2FileError){ sf, dep._2 };
        }

        CmdRouterAdd(
            sf->arena, &sf->scope->router, import, 
            MkIface(CmdRouterCmd, &dep._1->scope->export)
        );
    }


    if (!SFScope(&l->global, l->vm, sf, errs)) {
        APPEND(l->ready, sf);
        return (T2FileError){ sf, ErrSemantics };
    }

    Error err = SFInit(l->vm, sf);
    if (err.tab) {
        APPEND(l->ready, sf);
        return (T2FileError){ sf, err };
    }

    APPEND(l->ready, sf);
    return (T2FileError){ sf };
}

T2(SourceFilePtr, Error) Load(
    Loader *l, Str name, Str scriptName, SourceErrors *errs
) {
    for (i32 i = 0; i < l->files.len; i++) {
        SourceFile *sf = l->files.a[i];
        if (StrEqual(name, sf->name)) {
            if (sf->state != SFReady) {
                return (T2FileError){
                    sf,
                    Errorf("loader", "%q has already failed to load", sf->name)
                };
            }
            return (T2FileError){ sf };
        }
    }

    if (l->lastSourcePos == 0) {
        l->lastSourcePos = SourcePosTrap;
    }
    assert(l->lastSourcePos >= SourcePosTrap);

    T2FileError ret = ReadSourceFile(name, &l->lastSourcePos);
    if (ret._2.tab) {
        return ret;
    }
    SourceFile *sf = ret._1;
    sf->scriptName = StrCopy(sf->arena, scriptName);
    if (ret._1) {
        APPEND(l->files, sf);
    }
    return load(l, sf, NULL, errs);
}

Error Eval(Loader *l, Scope *scope, Str src, SourceErrors *errs) {
    if (l->lastSourcePos == 0) {
        l->lastSourcePos = SourcePosTrap;
    }
    assert(l->lastSourcePos >= SourcePosTrap);
    
    SourceFile *sf = NewSourceFileFromStr(src, &l->lastSourcePos);
    APPEND(l->files, sf);

    return load(l, sf, scope, errs)._2;
}

void UnloadAll(Loader *l) { 
    for (i32 i = l->ready.len - 1; i >= 0; i--) {
        FreeArena(l->ready.a[i]->arena);
    }
    free(l->ready.a);
    free(l->files.a);
}

SourceFile *LoaderGetBySourcePos(Loader *ld, SourcePos pos) {
    if (pos < SourcePosTrap || pos > ld->lastSourcePos) {
        Panicf("invalid source pos: %d", pos);
    }

    i32 l = -1, r = ld->files.len;
    while (l + 1 < r) {
        i32 m = l + (r-l)/2;
        SourceFile *sf = IDX(ld->files, m);
        if (sf->srcRange.begin <= pos) {
            l = m;
        } else {
            r = m;
        }
    }

    SourceFile *sf = IDX(ld->files, l);
    if (pos >= sf->srcRange.end) {
        Panicf("invalid source pos: %d", pos);
    }
    return sf;
}

static Str getFunction(NodeStmts stmts, SourcePos pos, Bytes buf) {
    Arena a = {};
    defer { FreeArena(&a); }
    for (i32 j = 0; j < stmts.len; j++) {
        if (stmts.a[j].base->range.begin > pos) {
            continue;
        }
        Nodes stack = NodeFindByPos(&a, stmts.a[j]._node, pos);
        for (i32 i = 0; i < stack.len; i++) {
            if (REV(stack, i).type == NFunc) {
                NodeFunc *f = REV(stack, i).func;
                buf.len = 0;
                FREE(FJoin(MkIface(FixedBytesWriter, &buf), f->names, S(" ")));
                return BytesToStr(buf);
            }
        }
    }
    return (Str){};
}

static Error renderSingle(Loader *l, Value location, RichBlock block) {
    if (VType(location) == VSourceRange) {
        SourceRange range = location.sourceRange.range;
        SourceFile *sf = LoaderGetBySourcePos(l, range.begin);
        SourceRangeInfo info = GetSourceRangeInfo(sf->src, sf->srcRange, range);

        char buf[128];
        Str func = getFunction(
            sf->stmts, range.begin, (Bytes){ buf, 0, sizeof(buf) }
        );
        if (sf->path.a == ReplPath.a) {
            TRY(RichPrint(
                block, "command executed at ", sf->name, ":\n"
            ));
        } else {
            TRY(RichPrint(
                block,
                "in ", BOLD, func, " at ",
                sf->name, ":", info.lineNumber, 
                ":\n"
            ));
        }
        RichBlock sub = ICALL(block, Block, (Style){});
        Error err = RichPrint(
            sub,
            StrTrimSpacesLeft(SUBSLICE(info.text, 0, info.begin)),
            BOLD, RED, SUBSLICE(info.text, info.begin, info.end),
            StrTrimSpacesRight(SUBSLICE(info.text, info.end, info.text.len)),
            "\n\n"
        );
        TRY(ErrJoin(err, ICALL(block, EndBlock, sub)));

    } else if (VType(location) == VBuiltinLocation) {

        CodeLocation *cl = location.staticPtr.ptr;
        if (!cl) {
            TRY(RichPrint(block, "<unknown builtin location>\n"));
            return NoError;
        }

        Str file = cl->file;
        if (StrHasPrefix(file, S("./"))) {
            file = SUBSLICE(file, 2, file.len);
        }

        TRY(RichPrint(block, BOLD, cl->func, " at ", file, ":", cl->line, "\n"));
    } else {
        TRY(RichPrint(block, "<unknown location>\n"));
    }

    return NoError;
}

static Error renderStack(Loader *l, Values stack, RichBlock block) {
    i8 width = ceil(log10(stack.len));
    for (i32 i = stack.len - 1; i >= 0; i--) {
        Value location = IDX(stack, i);

        TRY(RichPrint(block, "#", F(.width=width,.minus=1), i, " "));
        TRY(renderSingle(l, location, block));
    }
    return NoError;
}

static Error renderMultiError(Loader *l, Errors errs, RichBlock block) {
    Bytes buf = {};
    defer { free(buf.a); }

    for (i32 i = 0; i < errs.len; i++) {
        buf.len = 0;
        Error err = IDX(errs, i);
        ICALL(err, Error, MkIface(BytesWriter, &buf));
        TRY(RichPrintln(block, BOLD, ErrorKind(err), ": ", BytesToStr(buf)));
    }
    return NoError;
}

static bool showStackTrace(Loader *l, Values stack) {
    if (stack.len == 0) {
        return false;
    }
    if (stack.len > 1) {
        return true;
    }
    Value location = stack.a[0];
    if (VType(location) != VSourceRange) {
        return true;
    }
    SourceRange range = location.sourceRange.range;
    SourceFile *sf = LoaderGetBySourcePos(l, range.begin);
    return sf && sf->path.a != ReplPath.a;
}

void LoaderFormatError(Loader *l, Error err, Writer w) {
    RichBlock block = NewRichBlock(w);

    Errors *errs = CAST(err, ErrorsError);
    if (errs) {
        FREE(renderMultiError(l, *errs, block));
        FREE(EndRichBlock(w, block));
        return;
    }

    struct VMStackTrace *st = CAST(err, VMStackTraceError);
    if (st && st->used) {
        Values stack = (Values){ &st->stack[0].v, st->used };
        if (showStackTrace(l, stack)) {
            FREE(RichPrint(block, "Traceback:\n"));
            RichBlock sub = ICALL(block, Block, (Style){});
            FREE(renderStack(l, stack, sub));
            FREE(ICALL(block, EndBlock, sub));
        }
        err = st->err;
    }

    FREE(ErrorRichDisplay(err, block));
    FREE(EndRichBlock(w, block));
}

void InitRuntime(Runtime *r, Str2s environ) {
    r->arena  = (Arena){};
    r->global = (Global){
        .vars = ARENA_MAKE_SLICE(&r->arena, MuMemValues, 1, 128),
        .codeArena = &r->arena,
        .system = CmdSystem,
    };
    InitVM(&r->vm, &r->global);

    r->vm.in.imp  = MkIface(DirectReaderSrcImp,  &StdIn);
    r->vm.out.imp = MkIface(DirectWriterSinkImp, &StdOut);
    r->vm.err.imp = MkIface(DirectWriterSinkImp, &StdErr);

    MSet(&r->vm.env, MkMapFromStr2s(r->vm.zone, environ));

    r->loader = (Loader){
        .vm = &r->vm,
    };
    r->scope = (Scope){
        .type = STGlobal,
        .name = ReplPath,
        .frame = &r->loader.global,
        .router.default_ = MkIface(CmdRouterCmd, &Builtins),
    };
}

void FreeRuntime(Runtime *r) {
    FreeZone(r->vm.zone);
    FreeVM(&r->vm);
    for (i32 i = 0; i < r->global.vars.len; i++) {
        MClean(&r->global.vars.a[i].mem);
    }
    UnloadAll(&r->loader);
    FreeArena(&r->arena);
}

Error RuntimeEval(Runtime *r, Str in, SourceErrors *errs) {
    PUSH(bool, r->vm.inEnabled) = true;

    ThreadControlReset(ThisThread);
    InstallCancelHandlers(ThisThread);
    defer { RemoveCancelHandlers(); }

    return JOIN_ERRORS(
        Eval(&r->loader, &r->scope, in, errs),
        SinkFlushln(&r->vm.out),
        SinkFlushln(&r->vm.err)
    );
}

Error RuntimePreload(Runtime *r, Str file, SourceErrors *errs) {
    ThreadControlReset(ThisThread);
    InstallCancelHandlers(ThisThread);
    defer { RemoveCancelHandlers(); }

    T2(SourceFilePtr, Error) ret = Load(&r->loader, file, file, errs);
    SourceFile *sf = ret._1;
    Error err = ret._2;
    if (err.tab || errs->len > 0) {
        return err;
    }

    for (i32 i = 0; i < sf->scope->export.cmds.len; i++) {
        CmdName entry = IDX(sf->scope->export.cmds, i);
        CmdName *dup = CmdRouterFind(&r->scope.router, entry.name);
        if (dup) {
            err = ErrJoin(err, Errorf(
                "preload", "function %q from %q is already defined. Skipping",
                entry.name, file
            ));
            continue;
        }
        CmdRouterAdd(&r->arena, &r->scope.router, entry.name, entry.cmd);
    }
    return err;
}

Error RuntimeRunCmd(Runtime *r, Cmd cmd, Strs args) {
    ThreadControlReset(ThisThread);
    InstallCancelHandlers(ThisThread);
    defer { RemoveCancelHandlers(); }

    VMArgsSave(&r->vm, args.len);
    for (i32 i = 0; i < args.len; i++) {
        REV(r->vm.argstack, i).v = MkStr(r->vm.zone, IDX(args, i));
    }

    r->vm.fakePC = MkBuiltinLocation(NULL);
    return ICALL(cmd, Run, &r->vm);
}

T2(Cmd, Error) RuntimeLoadScript(Runtime *r, Str file, SourceErrors *errs) {
    assert(errs->len == 0);

    T2FileError ret = Load(&r->loader, file, file, errs);
    SourceFile *sf = ret._1;
    Error err = ret._2;
    if (err.tab || errs->len > 0) {
        return (T2(Cmd, Error)){ ._2 = ret._2 };
    }

    Str name = S("main");
    CmdName *fnMain = CmdRouterFind(&sf->scope->export, name);
    if (!fnMain) {
        return (T2(Cmd, Error)){};
    }
    return (T2(Cmd, Error)){ fnMain->cmd };
}

T2(Cmd, Error) RuntimeLoadTest(Runtime *r, Str file, SourceErrors *errs) {
    assert(errs->len == 0);

    T2FileError ret = Load(&r->loader, file, file, errs);
    SourceFile *sf = ret._1;
    Error err = ret._2;
    if (err.tab || errs->len > 0) {
        return (T2(Cmd, Error)){ ._2 = ret._2 };
    }

    Str name = S("test");
    CmdName *fnMain = CmdRouterFind(&sf->scope->export, name);
    if (!fnMain) {
        return (T2(Cmd, Error)){};
    }
    return (T2(Cmd, Error)){ fnMain->cmd };
}
