// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <unistd.h>
#include <errno.h>

#include "core/ansiterm.h"
#include "core/bytes.h"
#include "core/fmt.h"
#include "core/fs.h"
#include "core/vsn.h"

#include "builtin/formatters.h"
#include "richtext/doc.h"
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
    isize dot = BytesIndexByte(hostname, '.');
    if (dot > 0) {
        hostname.len = dot;
    }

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

static void preload(Runtime *runtime, Str file, SourceErrors *errs) {
    errs->len = 0;
    Error err = RuntimePreload(runtime, file, errs);
    if (errs->len > 0) {
        printErrors(&runtime->loader, *errs);
        errs->len = 0;
        err = ErrSkip(err, ErrSemantics);
        err = ErrSkip(err, ErrSyntax);
    }

    if (err.tab) {
        DECL_BUF_WRITER(bufErr, StdErr, 512);
        LoaderFormatError(&runtime->loader, err, bufErr);
        FREE(err);
    }
}

static Error shell(void *self, VM *vm) {
    defer { VMLeave(vm); }

    Runtime *runtime = self;
    SourceErrors errs = {};
    defer { free(errs.a); };

    // preload ~/.config/sy/shell.sy
    char *home = getenv("HOME");
    if (home != NULL || *home != '\0') {
        Arena tmp = {};
        defer { FreeArena(&tmp); }
        ZStr path = PathJoin(&tmp, StrCCopy(&tmp, home), S(".config/sy/shell.sy"));
        if (access(path.a, R_OK) == 0) {
            preload(runtime, path, &errs);
        } else if (errno != ENOENT) {
            EPrintf("sy: can't load %q: %w", path, LastErrNo());
        }
    }

    // preload files from the --preload option
    Value files = MTake(&vm->stack.a[0]);
    defer { VRelease(files); }
    for (isize i = 0, len = VLen(files); i < len; i++) {
        Value file = VIndexTake(files, i);
        defer { VRelease(file); }
        preload(runtime, VStrRef(&file), &errs);
    }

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

        struct FileCompleter fileComp = {
            .cwd = MBorrow(&runtime->vm.cwd),
        };
        struct CarapaceCompleter carapaceComp = {
            .cwd = cwd,
            .fallback = MkIface(FileCompleter, &fileComp),
        };
        struct PathCompleter pathComp = {
            .pathCache = &pathCache,
            .fallback = MkIface(CarapaceCompleter, &carapaceComp),
        };
        struct ScopeCompleter scopeComp = {
            .scope = &runtime->scope.router,
            .fallback = MkIface(PathCompleter, &pathComp),
        };
        struct TreeCompleter treeComp = {
            .cmdCompleter = MkIface(ScopeCompleter, &scopeComp),
            .fileCompleter = MkIface(FileCompleter, &fileComp),
            .vars = &runtime->scope.vars,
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

        bestlineStatus blStatus = 0;
        char *c = bestlineWithHistory(prompt.a, "sy", &blStatus);
        if (blStatus == BL_INT) {
            continue;
        }
        if (!c) {
            break;
        }

        err = RuntimeEval(runtime, InplaceStr(c), &errs);
        free(c);
        if (errs.len > 0) {
            printErrors(&runtime->loader, errs);
            errs.len = 0;
            err = ErrSkip(err, ErrSemantics);
            err = ErrSkip(err, ErrSyntax);
        }

        if (err.tab) {
            DECL_BUF_WRITER(bufErr, StdErr, 512);
            LoaderFormatError(&runtime->loader, err, bufErr);
            FREE(err);
        }
    }

    return NoError;
}

IMPLEMENT_PROTO(Cmd, syShellCmd, Runtime);
IMPLEMENT_CUSTOM(Cmd, syShellCmd, Runtime)
    .selfTI = &RuntimeTI,
    .Run = shell,
END_IMPLEMENT

#define PRELOAD_SUMMARY \
    "load functions from this file\n\n" \
    "sy will import this files and adds all exported functions to the scope of the shell. This is useful to create aliases or define functions for the session.\n\n" \
    "Hermetic properties of imports are still preserved: variables stay local and don't leak to the shell, imported function don't become global, i.e. other imports won't see them."

static const OptMapper SyShellOptsTemplate = {
    .name = S("sy shell"),
    .frame = { 1, 0 },
    .summary = S("run an interactive REPL"),
    .longOpts = CONST_SLICE(OptKVs, {
        .name = S("preload"),
        .dst.fmt = S("str"),
        .dst.fmtCmd = STR_FMT,
        .dst.varLoc = MkLocalVarLoc(0),
        .dst.summary = S(PRELOAD_SUMMARY),
        .append = true,
    }),
    .chain.cmd = { },
};

/*
 * run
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

    static const CodeLocation cl = {
        .func = S("sy run"),
        .file = S("cmd/sy/sy.c"),
        .line = __LINE__,
    };
    vm->fakePC = MkBuiltinLocation(&cl);
    RETURN_TAILCALL(cmd, Run, vm);
}

static Str runSummary(void *self) {
    return S("run a script");
}

IMPLEMENT_PROTO(Cmd, SyRunCmd, Runtime);
IMPLEMENT_CUSTOM(Cmd, SyRunCmd, Runtime)
    .selfTI = &RuntimeTI,
    .Run = run,
    .Summary = runSummary,
END_IMPLEMENT

/*
 * eval
 */
static Error eval(void *self, VM *vm) {
    defer { VMArgsRestore(vm); }
    Runtime *runtime = self;

    if (vm->argstack.len == 0) {
        return NoError;
    }

    Bytes code = {};
    defer { free(code.a); }
    for (i32 i = 0; i < vm->argstack.len; i++) {
        if (i) {
            BytesWrite(&code, B(" "));
        }
        TRY(VStrRawWrite(REV(vm->argstack, i).v, MkIface(BytesWriter, &code)));
    }

    SourceErrors errs = {};
    defer { free(errs.a); }

    static const CodeLocation cl = {
        .func = S("sy eval"),
        .file = S("cmd/sy/sy.c"),
        .line = __LINE__,
    };
    vm->fakePC = MkBuiltinLocation(&cl);
    Error err = RuntimeEval(runtime, BytesToStr(code), &errs);
    if (errs.len > 0) {
        printErrors(&runtime->loader, errs);
    }
    return err;
}

static Str evalSummary(void *self) {
    return S("evaluate a syshell expression");
}

IMPLEMENT_PROTO(Cmd, SyEvalCmd, Runtime);
IMPLEMENT_CUSTOM(Cmd, SyEvalCmd, Runtime)
    .selfTI = &RuntimeTI,
    .Run = eval,
    .Summary = evalSummary,
END_IMPLEMENT

/*
 * test
 */

typedef struct {
    i32 total;
    i32 failed;
} TestStats;

static void runTests(
    Runtime *runtime, VM *vm, Cmd tests, Bytes *testname, TestStats *stats
) {
    if (!tests.tab) {
        return;
    }

    CmdRouter *r = CAST(tests, CmdRouterCmd);
    if (!r) {
        Value run = MBorrow(&vm->stack.a[1]);
        bool skip = false;
        for (isize i = 0; i < VLen(run); i++) {
            skip = true;
            Value item = VIndexInt(run, i);
            if (VIsStr(item) && StrHasPrefix(BytesToStr(*testname), VStrRef(&item))) {
                skip = false;
                break;
            }
        }
        if (skip) {
            return;
        }

        stats->total++;
        VMArgsSave(vm, 0);

        static const CodeLocation cl = {
            .func = S("sy test"),
            .file = S("cmd/sy/sy.c"),
            .line = __LINE__,
        };
        vm->fakePC = MkBuiltinLocation(&cl);

        HoldMod holder = {
            .cmd = tests
        };
        if (!VIsTrue(vm->stack.a[0].v)) {
            tests = MkIface(HoldModCmd, &holder);
        } else {
            EPrintf("\ttest %s\n", BytesToStr(*testname));
        }

        Error err = ICALL(tests, Run, vm);
        if (err.tab) {
            stats->failed++;
            DECL_BUF_WRITER(bufErr, StdErr, 512);
            LoaderFormatError(&runtime->loader, err, bufErr);
            FREE(err);
        }
        return;
    }

    isize oldLen = testname->len;
    for (i32 i = 0; i < r->cmds.len; i++) {
        if (testname->len > 0) {
            BytesWrite(testname, B(" "));
        }
        BytesWrite(testname, StrToBytes(r->cmds.a[i].name));

        runTests(runtime, vm, r->cmds.a[i].cmd, testname, stats);
        testname->len = oldLen;
    }
}

static Error test(void *self, VM *vm) {
    Runtime *runtime = self;
    defer { VMLeave(vm); VMArgsRestore(vm); }

    TestStats overall = {};

    Bytes name = {};
    defer { free(name.a); }

    for (;;) {
        Value v = VMArgsPop(vm, 0);
        if (VType(v) == VEnd) {
            break;
        }
        defer { VRelease(v); }

        monotonic start = NOW();

        if (VIsTrue(vm->stack.a[0].v)) {
            EPrintf("Running tests from %s\n", VStrRef(&v));
        }

        SourceErrors errs = {};
        T2(Cmd, Error) ret = RuntimeLoadTest(
            runtime, VStrRef(&v), &errs
        );
        Cmd cmd = ret._1;
        Error err = ret._2;

        if (errs.len > 0) {
            printErrors(&runtime->loader, errs);
            free(errs.a);
            return err;
        }
        if (err.tab) {
            return err;
        }
        if (!cmd.tab) {
            continue;
        }

        TestStats stats = {};
        runTests(runtime, vm, cmd, &name, &stats);
        overall.total  += stats.total;
        overall.failed += stats.failed;
        Printf(
            "%.3fs %s\n",
            (f64)SINCE(start) / (f64)Second, VStrRef(&v)
        );
    }

    Printf("%d tests, %d failed\n", overall.total, overall.failed);

    return NoError;
}
IMPLEMENT_PROTO(Cmd, syTestCmd, Runtime);
IMPLEMENT_CUSTOM(Cmd, syTestCmd, Runtime)
    .selfTI = &RuntimeTI,
    .Run = test
END_IMPLEMENT

#define TEST_DESC \
    "sy test will sequentially run tests in the specified files: each file is first imported, then all subcommands of `fn test` will be executed.\n"

static const OptMapper SyTestOptsTemplate = {
    .name = S("sy test"),
    .frame = { 2, 0 },
    .summary = S("run tests"),
    .description = MkIface(StrDoc, &S(TEST_DESC)),
    .longOpts = CONST_SLICE(OptKVs, {
        .name = S("verbose"),
        .dst.fmt = S("bool"),
        .dst.fmtCmd = BOOL_FMT,
        .dst.varLoc = MkLocalVarLoc(0),
        .dst.summary = S("more output"),
        .isBool = true,
    }, {
        .name = S("run"),
        .dst.varLoc = MkLocalVarLoc(1),
        .dst.summary = S("run only these tests"),
        .append = true,
    }),
    .shortOpts = CONST_SLICE(OptKVs, {
        .name = S("v"),
        .dst.fmt = S("bool"),
        .dst.fmtCmd = BOOL_FMT,
        .dst.varLoc = MkLocalVarLoc(0),
        .dst.summary = S("more output"),
        .isBool = true,
    }, {
        .name = S("r"),
        .dst.varLoc = MkLocalVarLoc(1),
        .dst.summary = S("run only these tests"),
        .append = true,
    }),
    .chain.elipsis = &(ArgDst){
        .name = S("files"),
    },
    .leaveElipsis = true,
    .chain.cmd = { },
};

/*
 * version
 */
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

static Str versionSummary(void *self) {
    return S("show syshell version and copyright");
}

IMPLEMENT_PROTO(Cmd, SyVersionCmd, Runtime);
IMPLEMENT_CUSTOM(Cmd, SyVersionCmd, Runtime)
    .selfTI = &RuntimeTI,
    .Run = version,
    .Summary = versionSummary,
END_IMPLEMENT

/*
 * help
 */
static Error help(void *self, VM *vm) {
    CmdRouter *router = self;
    defer { VMArgsRestore(vm); }

    return SinkPutDoc(&vm->out, (Doc){ CmdRouterCmd.Doc, router });
}

static Str helpSummary(void *self) {
    return S("show this help");
}

IMPLEMENT_PROTO(Cmd, SyHelpCmd, CmdRouter);
IMPLEMENT_CUSTOM(Cmd, SyHelpCmd, CmdRouter)
    .selfTI = &CmdRouterTI,
    .Run = help,
    .Summary = helpSummary,
END_IMPLEMENT

/*
 * fallback
 */
static Error fallback(void *self, VM *vm) {
    if (vm->argstack.len == 0) {
        VMEnterFrame(vm, SyShellOptsTemplate.frame);
        VMArgsRestore(vm);
        return shell(self, vm);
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

    ARENA_NEW(a, OptMapper, shellOpts) SyShellOptsTemplate;
    shellOpts->chain.cmd = MkIface(syShellCmd, r);

    ARENA_NEW(a, OptMapper, testOpts) SyTestOptsTemplate;
    testOpts->chain.cmd = MkIface(syTestCmd, r);

    CmdName commands[] = {
        { S("run"),       MkIface(SyRunCmd,  r) },
        { S("shell"),     MkIface(OptMapperCmd, shellOpts) },
        { S("repl"),      MkIface(OptMapperCmd, shellOpts), .skip = true },
        { S("eval"),      MkIface(SyEvalCmd, r) },
        { S("-c"),        MkIface(SyEvalCmd, r), .skip = true },
        { S("--command"), MkIface(SyEvalCmd, r), .skip = true },
        { S("test"),      MkIface(OptMapperCmd, testOpts) },
        { S("version"),   MkIface(SyVersionCmd, r) },
        { S("--version"), MkIface(SyVersionCmd, r), .skip = true },
        { S("-v"),        MkIface(SyVersionCmd, r), .skip = true },
        { S("help"),      MkIface(SyHelpCmd, router) },
        { S("--help"),    MkIface(SyHelpCmd, router), .skip = true },
        { S("-h"),        MkIface(SyHelpCmd, router), .skip = true },
    };

    CmdNames cmds = { commands, ARRAY_LEN(commands) };
    *router = (CmdRouter){
        .name = S("sy"),
        .summary = S("system shell"),
        .cmds = ARENA_COPY_SLICE(a, CmdNames, cmds),
        .hashes = ARENA_MAKE_SLICE(a, u32s, cmds.len, cmds.len),
        .default_ = MkFunc(Cmd, fallback, r),
    };
    CmdRouterRehash(router);
    return MkIface(CmdRouterCmd, router);
}
