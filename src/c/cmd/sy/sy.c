// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <unistd.h>

#include "core/ansiterm.h"
#include "core/bytes.h"
#include "core/fmt.h"
#include "core/vsn.h"

#include "vm/command.h"

#include "cmd/sy/bestline.h"
#include "cmd/sy/completion.h"
#include "cmd/sy/pathlookup.h"
#include "cmd/sy/sy.h"

/*
 * REPL
 */
static Error SourceErrorRich(
    struct SourceError *err, Str filename, SourceRange fileRange, Str source, RichBlock b
) {
    SourceRangeInfo info = GetSourceRangeInfo(source, fileRange, err->range);

    Str codeIndent;
    if (filename.a != ReplPath.a) {
        codeIndent = S("");
        TRY(RichPrint(
            b,
            BOLD, filename, BOLD, ":",
            BOLD, info.lineNumber, BOLD, ":",
            BOLD, info.runeNumber, BOLD, ": "
        ));
    } else {
        codeIndent = S("   ");
        TRY(RichPrint(b, "error: "));
    }
    return RichPrint(
        b, err->msg, "\n",
        codeIndent, SUBSLICE(info.text, 0, info.begin),
        BOLD, RED, SUBSLICE(info.text, info.begin, info.end),
        SUBSLICE(info.text, info.end, info.text.len),
        "\n"
    );
}

static void printErrors(Loader *l, SourceErrors errs) {
    DECL_BUF_WRITER(bufErr, StdErr, 512);

    RichBlock block = NewRichBlock(bufErr);
    for (i32 i = 0; i < errs.len; i++) {
        SourceFile *sf = LoaderGetBySourcePos(l, errs.a[i]->range.begin);

        Error err = SourceErrorRich(
            errs.a[i], sf->path, sf->srcRange, sf->src, block
        );
        FREE(err);
        SourceError.Free(errs.a[i]);
    }
    FREE(EndRichBlock(bufErr, block));
}

static Error mkPrompt(Str cwd, Writer w) {
    Bytes hostname = LOCAL(Bytes, 256);
    if (gethostname(hostname.a, hostname.cap)) {
        hostname.a[0] = '?';
        hostname.a[1] = '\0';
    }
    hostname.len = strnlen(hostname.a, hostname.cap);

    Arena a = {};
    defer { FreeArena(&a); }
    Str user = StrCCopy(&a, getenv("USER"));

    TRY(FPrint(
        w,
        B("\x1b[32m"), // green
        user,
        S("@"),
        hostname,
        B("\x1b[0m"), // no color
        S(" "),
        B("\x1b[32m") // green
    )); 

    // now, print a short path
    Str home = StrCCopy(&a, getenv("HOME"));
    if (home.len > 1 && LAST(home) == '/') {
        home.len--;
    }
    if (cwd.len > 1 && LAST(cwd) == '/') {
        cwd.len--;
    }
    if (StrHasPrefix(cwd, home)) {
        TRY(FPutLit("~", w));
        cwd = SUBSLICE(cwd, home.len, cwd.len);
    }

    Strs components = StrSplitByte(&a, cwd, '/');
    for (i32 i = 0; i < components.len - 1; i++) {
        Str component = components.a[i]; 
        if (components.len) {
            isize pos = 0;
            StrNextRune(component, &pos);
            TRY(FPuts(SUBSLICE(component, 0, pos), w));
        }
        TRY(FPutLit("/", w));
    }
    if (components.len > 0) {
        TRY(FPuts(LAST(components), w));
    }

    return FPrint(
        w,
        B("\x1b[0m"), // no color
        S(">> "),
        B("\0")   // bestline expects ZStr
    );
}

static Error repl(void *self, VM *vm) {
    VMArgsRestore(vm);

    Runtime *runtime = self;
    SourceErrors errs = {};
    defer { free(errs.a); };

    Arena pathCacheArena = {};
    defer { FreeArena(&pathCacheArena); }
    Str path = InplaceStr(getenv("PATH"));
    PathCache pathCache = NewPathCache(
        &pathCacheArena, StrSplitByte(&pathCacheArena, path, ':')
    );

    Bytes prompt = {};
    defer { free(prompt.a); }
    
    for (;;) {
        ZStr cwd = VDirRef(runtime->vm.cwd.v);

        struct PathCompleter pathComp = {
            .pathCache = &pathCache,
            .fallback = MkIface(CarapaceCompleter, &cwd)
        };
        struct ScopeCompleter scopeComp = {
            .scope = &runtime->scope.router,
            .fallback = MkIface(PathCompleter, &pathComp),
        };
        struct TreeCompleter treeComp = {
            MkIface(ScopeCompleter, &scopeComp),
            &runtime->scope.vars,
        };
        bestlineCompleter = MkIface(TreeCompleter, &treeComp);

        if (ANSITermCursor(&StdTerm).x > 1) {
            Printf("⏎\n");
        }
        prompt.len = 0;
        Error err = mkPrompt(cwd, MkIface(BytesWriter, &prompt));
        if (err.tab) {
            prompt.len = 0;
            FREE(err);
            err = NoError;
            BytesWrite(&prompt, B(">> \0"));
        }
        char *c = bestlineWithHistory(prompt.a, "sy");
        if (!c) {
            break;
        }

        err = RuntimeEval(runtime, InplaceStr(c), &errs);
        free(c);
        if (errs.len > 0) {
            printErrors(&runtime->loader, errs);
            errs.len = 0;
            if (!err.tab) {
                continue;
            }
        }

        if (err.tab) {
            DECL_BUF_WRITER(bufErr, StdErr, 512);
            LoaderFormatError(&runtime->loader, err, bufErr);
            FREE(err);
        }
    }

    return NoError;
}

/*
 * run and other small commands
 */
static Error run(void *self, VM *vm) {
    Runtime *runtime = self;

    if (vm->argstack.len == 0) {
        VMArgsRestore(vm);
        return Errorf("run", "run: script name is not provided");
    }

    Value top = VMArgsPop(vm, 0);
    SourceErrors errs = {};
    T2(Cmd, Error) ret = RuntimeLoadScript(
        runtime, VStrRef(&top), &errs
    );
    VRelease(top);
    Cmd cmd = ret._1;
    Error err = ret._2;

    if (errs.len > 0) {
        printErrors(&runtime->loader, errs);
        free(errs.a);
        VMArgsRestore(vm);
        return err;
    }
    if (err.tab) {
        VMArgsRestore(vm);
        return err;
    }

    if (!cmd.tab) {
        VMArgsRestore(vm);
        return NoError;
    }
    RETURN_TAILCALL(cmd, Run, vm);
}

static Error eval(void *self, VM *vm) {
    defer { VMArgsRestore(vm); }
    Runtime *runtime = self;

    if (vm->argstack.len == 0) {
        return NoError;
    }

    Bytes code = {};
    for (i32 i = 0; i < vm->argstack.len; i++) {
        if (i) {
            BytesWrite(&code, B(" "));
        }
        TRY(VStrRawWrite(REV(vm->argstack, i).v, MkIface(BytesWriter, &code)));
    }

    SourceErrors errs = {};
    Error err = RuntimeEval(runtime, BytesToStr(code), &errs);
    if (errs.len > 0) {
        free(errs.a);
        printErrors(&runtime->loader, errs);
    }
    return err;
}

static Error version(void *self, VM *vm) {
    defer { VMArgsRestore(vm); }

    Printf("%s %s (Built %s)\n", ProgramInfo.name, ProgramInfo.version, BuildDate);
    Printf("Copyright (C) %s\n", ProgramInfo.copyright);
    Printf("License %s\n\n", ProgramInfo.license);

    Printf("Dependencies:\n");
    for (i32 i = 0; i < DepsInfo.len; i++) {
        ComponentInfo dep = IDX(DepsInfo, i);
        Printf(" - %-8s %-12s Copyright (C) %s\n", dep.name, dep.license, dep.copyright);
    }
    return NoError;
}

static Error help(void *self, VM *vm) {
    CmdRouter *router = self;
    defer { VMArgsRestore(vm); }

    Writer w = MkIface(SinkWriter, &vm->out);
    RichBlock b = NewRichBlock(w);

    return JOIN_ERRORS(
        CmdRouterCmd.Help(router, b),
        EndRichBlock(w, b)
    );
}

static Error fallback(void *self, VM *vm) {
    if (vm->argstack.len == 0) {
        return repl(self, vm);
    }

    Str top = VStrRef(&LAST(vm->argstack).v);
    if (StrHasPrefix(top, S("/")) || StrHasPrefix(top, S("."))) {
        return run(self, vm);
    }

    defer { VMArgsRestore(vm); }
    return Errorf("sy", "no such command %q", top);
}

Cmd NewSy(Arena *a, Runtime *r) {
    ARENA_NEW(a, CmdRouter, router) {};

    CmdName commands[] = {
        { S("run"),       MkFunc(Cmd, run, r) },
        { S("repl"),      MkFunc(Cmd, repl, r) },
        { S("eval"),      MkFunc(Cmd, eval, r) },
        { S("-c"),        MkFunc(Cmd, eval, r), .skip = true },
        { S("--command"), MkFunc(Cmd, eval, r), .skip = true },
        { S("version"),   MkFunc(Cmd, version, r) },
        { S("--version"), MkFunc(Cmd, version, r), .skip = true },
        { S("-v"),        MkFunc(Cmd, version, r), .skip = true },
        { S("help"),      MkFunc(Cmd, help, router) },
        { S("--help"),    MkFunc(Cmd, help, router), .skip = true },
        { S("-h"),        MkFunc(Cmd, help, router), .skip = true },
    };

    CmdNames cmds = { commands, ARRAY_LEN(commands) };
    *router = (CmdRouter){
        .name = S("sy"),
        .description = S("system shell"),
        .cmds = ARENA_COPY_SLICE(a, CmdNames, cmds),
        .hashes = ARENA_MAKE_SLICE(a, u32s, cmds.len, cmds.len),
        .default_ = MkFunc(Cmd, fallback, r),
    };
    CmdRouterRehash(router);
    return MkIface(CmdRouterCmd, router);
}
