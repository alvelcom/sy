// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <errno.h>
#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <unistd.h>

#include "core/arena.h"
#include "core/buffered_io.h"
#include "core/bufread.h"
#include "core/bytes.h"
#include "core/defer.h"
#include "core/fs.h"
#include "core/hash.h"
#include "core/reflection.h"
#include "core/system.h"

#include "ast/printer.h"
#include "vm/command.h"
#include "vm/type_strs_proto.h"
#include "vm/type_dir_proto.h"

#include "cmd/sy/completion.h"
#include "cmd/sy/pathlookup.h"

#define NoCompletions (T2(Completions, Freer)){}

TYPE_INFO_IFACE(CmdCompleter);

/*
 * Command completion
 */

static T2(Completions, Freer) chainComplete(CmdCompleter comp, Strs words) {
    if (!comp.tab) {
        return NoCompletions;
    }
    return ICALL(comp, Complete, words);
}

/*
 * TreeCompleter
 */

typedef struct {
    VarDefs *vars;

    Str src;
    i32 pos;

    Nodes stack;

    CmdCompleter cmdCompleter;
    CmdCompleter fileCompleter;
} treeCompleterState;

static CompleteResult compVar(treeCompleterState *arg) {
    Arena *a = NewArena();
    Completions out = {};

    Node last = LAST(arg->stack);
    SourceRange range = last.base->range;
    Str prefix = {};
    if (last.type == NVar) {
        NodeVar *var = last.var;
        prefix = var->name;
    }

    Str common = {"", -1};
    for (i32 i = 0; i < arg->vars->len; i++) {
        Str name = IDX(*arg->vars, i)->name;
        if (!StrHasPrefix(name, prefix)) {
            continue;
        }

        common = common.len == -1 ? name : StrCommonPrefix(common, name);

        Completion comp = {
            .text = StrReplaceIndex(a, arg->src, range.begin+1, range.end, name),
            .display = APrintf(a, "$%s", name),
        };
        APPEND_ARENA(a, out, comp);
    }

    Str immediate = {};
    if (common.len > 0) {
        immediate = StrReplaceIndex(a, arg->src, range.begin+1, range.end, common);
    }

    return (CompleteResult){ immediate, out, MkIface(ArenaFreer, a) };
}

static Str quickEvalExpr(Arena *a, treeCompleterState *arg, NodeExpr expr);
static Str quickEvalWord(Arena *a, treeCompleterState *arg, NodeWord *word) {
    StrBuf sb = {};
    for (i32 i = 0; i < word->exprs.len; i++) {
        NodeExpr expr = word->exprs.a[i];
        if (expr.base->range.begin > arg->pos) {
            break;
        }
        Str cur = quickEvalExpr(a, arg, expr);
        sb = StrBufAppendArena(a, sb, cur);
    }
    return StrBufToStr(sb);
}

static Str quickEvalExpr(Arena *a, treeCompleterState *arg, NodeExpr expr) {
    switch (expr.type) {
    default: {
        return S("\b"); // special symbol to denote non-computable stuff
    }
    case NNum: case NStr: {
        SourceRange range = expr.base->range;
        return SUBSLICE(
            arg->src,
            range.begin,
            CLAMP(arg->pos, range.begin, range.end)
        );
    }
    case NWord: return quickEvalWord(a, arg, expr.word);
    }
}

static i32 dashes(Str s) {
    assume(s.len >= 0);
    if (s.len == 0 || s.a[0] != '-') { return 0; };
    if (s.len == 1 || s.a[1] != '-') { return 1; };
    if (s.len == 2 || s.a[2] != '-') { return 2; };
    return 3;
}

static i32 completionCmpDesc(const void *a, const void *b, void *extra) {
    const Completion *left = a, *right = b;
    i32 out = StrCompare(left->description, right->description);
    if (out != 0) {
        return out;
    }
    return CMP(left->display.len, right->display.len);
}

static i32 completionCmpDisplay(const void *a, const void *b, void *extra) {
    const Completion *left = a, *right = b;
    i32 dashesLeft = dashes(left->display);
    i32 dashesRight = dashes(right->display);
    if (dashesLeft != dashesRight) {
        return CMP(dashesLeft, dashesRight);
    }
    return StrCompare(left->display, right->display);
}

static Completions joinByDescription(Arena *a, Completions comps) {
    if (comps.len == 0) {
        return (Completions){};
    } else if (comps.len < 10) {
        QSORT(comps, completionCmpDisplay, NULL);
        return comps;
    }

    QSORT(comps, completionCmpDesc, NULL);
    i32 j = 0;
    for (i32 i = 0; i < comps.len; i++) {
        Completion cur = comps.a[i];
        if (cur.description.len < 4) {
            comps.a[j++] = cur;
            continue;
        }

        for (;;) {
            i++;
            if (i >= comps.len ||
                !StrEqual(cur.description, comps.a[i].description)
            ) {
                i--;
                break;
            }
            cur.display = APrintf(
                a, "%s %s", cur.display, comps.a[i].display
            );
        }
        comps.a[j++] = cur;
    }
    comps = SUBSLICE(comps, 0, j);
    QSORT(comps, completionCmpDisplay, NULL);
    return comps;
}

static CompleteResult compExec(treeCompleterState *arg, i32 execIdx) {
    NodeExec *exec = IDX(arg->stack, execIdx).exec;

    Arena tmp = {};
    defer { FreeArena(&tmp); }
    Strs words = {};

    i32 wordBegin = 0;
    i32 last = 0;
    for (i32 i = 0; i < exec->words.len; i++) {
        last = i;
        NodeExpr node = exec->words.a[i];
        if (node.base->range.begin > arg->pos) {
            break;
        }
        wordBegin = node.base->range.begin;
        APPEND_ARENA(&tmp, words, quickEvalExpr(&tmp, arg, node));
    }
    if (exec->words.len && exec->words.a[last].base->range.end < arg->pos) {
        wordBegin = arg->pos;
        APPEND_ARENA(&tmp, words, S(""));
    }

    T2(Completions, Freer) ret = ICALL(arg->cmdCompleter, Complete, words);
    Arena *a = ArenaFromFreer(ret._2);
    Completions out = joinByDescription(a, ret._1);
    Str common = {};
    for (i32 i = 0; i < out.len; i++) {
        Str text = out.a[i].text;
        common = i == 0 ? text : StrCommonPrefix(common, text);
        out.a[i].text = StrReplaceIndex(a, arg->src, wordBegin, arg->pos, text);
    }
    if (out.len == 1 && common.len > 0 && LAST(common) != '/') {
        common = APrintf(a, "%s ", common);
    }

    Str immediate = {};
    if (common.len > 0) {
        immediate = StrReplaceIndex(a, arg->src, wordBegin, arg->pos, common);
    }

    return (CompleteResult){ immediate, out, MkIface(ArenaFreer, a) };
}

static CompleteResult compLocalFile(
    treeCompleterState *arg, Str path, i32 beginPos, i32 endPos
) {
    Strs words = LOCAL(Strs, 1);
    APPEND_LOCAL(words, path);
    T2(Completions, Freer) ret = chainComplete(arg->fileCompleter, words);
    Completions comps = ret._1;
    Arena *a = ArenaFromFreer(ret._2);

    Str common = {};
    for (i32 i = 0; i < comps.len; i++) {
        Str fullpath = comps.a[i].text;
        common = i == 0 ? fullpath : StrCommonPrefix(common, fullpath);

        comps.a[i].text = StrReplaceIndex(a, arg->src, beginPos, endPos, fullpath);
    }

    Str immediate = {};
    if (common.len > 0) {
        immediate = StrReplaceIndex(a, arg->src, beginPos, endPos, common);
    }

    return (CompleteResult){ immediate, comps, MkIface(ArenaFreer, a) };
}

static CompleteResult compRedirect(treeCompleterState *arg, i32 idx) {
    NodeRedirect *redir = IDX(arg->stack, idx).redirect;

    if (arg->pos < redir->arrow.end) {
        return (CompleteResult){};
    }
    Arena tmp = {};
    defer { FreeArena(&tmp); }

    Str file = quickEvalExpr(&tmp, arg, redir->file);
    i32 beginLex;
    if (redir->file.type != NNull) {
        beginLex = redir->file.base->range.begin;
    } else {
        beginLex = redir->arrow.end;
    }
    return compLocalFile(arg, file, beginLex, arg->pos);
}

static CompleteResult compStr(treeCompleterState *arg) {
    i32 idx = arg->stack.len - 2;
    if (idx >= 0 && IDX(arg->stack, idx).type == NWord) {
        idx--;
    }
    if (idx >= 0 && IDX(arg->stack, idx).type == NExec) {
        return compExec(arg, idx);
    }
    if (idx >= 0 && IDX(arg->stack, idx).type == NRedirect) {
        return compRedirect(arg, idx);
    }
    return (CompleteResult){};
}

static CompleteResult treeComplete(treeCompleterState *arg);

static CompleteResult compBin(treeCompleterState *arg) {
    NodeBinCmd *cmd = LAST(arg->stack).binCmd;

    if (arg->pos > cmd->opLexems[0].begin) {
        return (CompleteResult){};
    }

    treeCompleterState copy = *arg;
    Arena tmp = {};
    defer { FreeArena(&tmp); }
    APPEND_ARENA(&tmp, copy.stack, cmd->left._node);
    return treeComplete(&copy);
}

static CompleteResult compInlineCmd(treeCompleterState *arg) {
    NodeInlineCmd *cmd = LAST(arg->stack).inlineCmd;

    if (arg->pos > cmd->right.begin) {
        return (CompleteResult){};
    }

    treeCompleterState copy = *arg;
    Arena tmp = {};
    defer { FreeArena(&tmp); }
    APPEND_ARENA(&tmp, copy.stack, cmd->cmd._node);
    return treeComplete(&copy);
}

static CompleteResult treeComplete(treeCompleterState *arg) {
    switch (LAST(arg->stack).type) {
    default:    return (CompleteResult){};
    case NVar:  return compVar(arg);
    case NPath: return compVar(arg);
    case NStr:  return compStr(arg);
    case NExec: return compExec(arg, arg->stack.len - 1);
    case NRedirect: return compRedirect(arg, arg->stack.len - 1);

    // phony completions to fix bad node matching
    case NBinCmd:    return compBin(arg);
    case NInlineCmd: return compInlineCmd(arg);
    }
}

static CompleteResult TreeComplete(void *self, Str in, i32 pos) {
    struct TreeCompleter *c = self;

    Arena tmp = {};
    SourceErrors errs = {};

    defer {
        for (i32 i = 0; i < errs.len; i++) {
            Error err = MkIface(SourceError, errs.a[i]);
            FREE(err);
        }
        free(errs.a);
        FreeArena(&tmp);
    }

    treeCompleterState arg = {
        .cmdCompleter = c->cmdCompleter,
        .fileCompleter = c->fileCompleter,
        .vars = c->vars,
        .src = in,
        .pos = pos,
    };

    Lexems lexems = Lexer(&tmp, in, 0, &errs);
    if (errs.len > 0) {
        return (CompleteResult){};
    }

    NodeStmts stmts = SyREPLParse(&tmp, in, lexems, 0, &errs);
    for (i32 i = 0; i < stmts.len; i++) {
        Node stmt = stmts.a[i]._node;
        Nodes stack = NodeFindByPos(&tmp, stmt, pos);
        if (stack.len) {
            arg.stack = stack;
            break;
        }
    }

    if (arg.stack.len == 0) {
        return (CompleteResult){};
    }

    return treeComplete(&arg);
}

IMPLEMENT_CUSTOM(Completer, TreeCompleter, struct TreeCompleter)
    .Complete = TreeComplete,
END_IMPLEMENT

/*
 * External completion via Carapace or Fish
 */

static void execFish(Strs words) {
    Bytes complete = {};
    Writer w = MkIface(BytesWriter, &complete);
    BytesWrite(&complete, B("complete -C \""));
    Error err = FJoin(w, words, S(" "));
    if (err.tab) {
        FREE(err);
        return;
    }
    BytesWrite(&complete, B("\"\0"));

    charPtrs args = {};
    APPEND(args, "fish");
    APPEND(args, "-c");
    APPEND(args, complete.a);
    APPEND(args, NULL);

    execvp(args.a[0], args.a);
}

static void execCarapace(Strs words) {
    Arena tmp = {};

    Bytes path = {};
    BytesWrite(&path, StrToBytes(InplaceStr(getenv("PATH"))));
    BytesWrite(&path, B(":"));
    BytesWrite(&path, StrToBytes(BinaryFolder(&tmp)));
    BytesWrite(&path, B("\0"));
    setenv("PATH", path.a, 1);

    charPtrs args = {};
    APPEND(args, "carapace");
    APPEND(args, CStrCopy(&tmp, IDX(words, 0)));
    APPEND(args, "fish");
    for (i32 i = 0; i < words.len; i++) {
        APPEND(args, CStrCopy(&tmp, words.a[i]));
    }
    APPEND(args, NULL);

    execvp(args.a[0], args.a);

    // fallback to fish
    execFish(words);
}

static T2(Completions, Freer) carapaceComplete(void *self, Strs words) {
    struct CarapaceCompleter *comp = self;

    int fds[2] = {};
    if (pipe2(fds, O_CLOEXEC)) {
        return chainComplete(comp->fallback, words);
    }
    defer { close(fds[0]); }

    pid_t pid = Fork();
    switch (pid) {
    case -1:
        return chainComplete(comp->fallback, words);
    case 0: {
        chdir(comp->cwd.a);
        dup2(open("/dev/null", O_RDONLY | O_CLOEXEC), 0);
        dup2(fds[1], 1);
        dup2(open("/dev/null", O_WRONLY | O_CLOEXEC), 2);
        execCarapace(words);
        _exit(1);
    }
    default:
    }

    close(fds[1]);

    char space[4096];
    struct BufferedReader bufReader = {
        .r = MkFDReader(fds[0]),
        .originalBuf = (Bytes){ space, 0, sizeof(space) },
    };
    Reader br = MkIface(BufferedReader, &bufReader);

    Bytes lineBuf = {};
    defer { free(lineBuf.a); }

    Arena *a = NewArena();
    Completions out = {};
    for (;;) {
        lineBuf.len = 0;
        Error err = ReaderAppendNextLine(br, &lineBuf);
        if (err.tab) {
            FREE(err);
            break;
        }
        if (lineBuf.len == 0) {
            continue;
        }

        Str line = StrCopy(a, BytesToStr(lineBuf));

        Completion c;
        isize tab = StrIndexByte(line, '\t');
        if (tab == -1) {
            c = (Completion){
                .text = line,
                .display = line,
            };
        } else {
            Str text = SUBSLICE(line, 0, tab);
            c = (Completion){
                .text = text,
                .display = text,
                .description = SUBSLICE(line, tab + 1, line.len),
            };
        }
        APPEND_ARENA(a, out, c);
    }
    waitpid(pid, 0, 0);

    if (out.len == 0) {
        FreeArena(a);
        return chainComplete(comp->fallback, words);
    }

    return (T2(Completions, Freer)){ out, MkIface(ArenaFreer, a) };
}

IMPLEMENT_CUSTOM(CmdCompleter, CarapaceCompleter, Empty)
    .Complete = carapaceComplete,
END_IMPLEMENT

/*
 * PathCompleter
 */
static T2(Completions, Freer) pathComplete(void *self, Strs words) {
    struct PathCompleter *tc = self;
    if (words.len == 0) {
        return NoCompletions;
    }
    if (words.len > 1) {
        return chainComplete(tc->fallback, words);
    }

    Str prefix = IDX(words, 0);
    Strs commands = StrsWithPrefix(tc->pathCache->names, prefix);

    if (commands.len == 0) {
        return chainComplete(tc->fallback, words);
    }

    Arena *a = NewArena();
    Completions out = ARENA_MAKE_SLICE(a, Completions, commands.len, commands.len);
    for (i32 i = 0; i < commands.len; i++) {
        out.a[i].text = StrCopy(a, commands.a[i]);
        out.a[i].display = out.a[i].text;
    }

    return (T2(Completions, Freer)){ out, MkIface(ArenaFreer, a) };
}

IMPLEMENT_CUSTOM(CmdCompleter, PathCompleter, struct PathCompleter)
    .Complete = pathComplete,
END_IMPLEMENT

/*
 * ScopeCompleter
 */
static void scopeMatchPrefix(Arena *a, Str prefix, CmdRouter *router, Completions *out) {
    if (router == NULL) {
        return;
    }
    for (i32 i = 0; i < router->cmds.len; i++) {
        CmdName *sub = &IDX(router->cmds, i);
        if (StrHasPrefix(sub->name, prefix)) {
            Str description = {};
            if (sub->cmd.tab->Summary) {
                description = ICALL(sub->cmd, Summary);
            }
            APPEND_ARENA(a, *out, ((Completion){
                .text = router->cmds.a[i].name,
                .display = router->cmds.a[i].name,
                .description = description
            }));
        }
    }
    scopeMatchPrefix(a, prefix, CAST(router->default_, CmdRouterCmd), out);
}

static T2(Completions, Freer) omComplete(OptMapper *om, Strs words) {
    if (words.len == 0) {
        return NoCompletions;
    }

    for (i32 i = 0; i < words.len - 1; i++) {
        if (StrEqual(words.a[i], S("--"))) {
            return NoCompletions;
        }
    }

    Arena *a = NewArena();
    Completions out = {};

    Str prefix = LAST(words);
    if (StrEqual(prefix, S("-"))) {
        for (i32 i = 0; i < om->longOpts.len; i++) {
            OptKV opt = om->longOpts.a[i];
            Str key = APrintf(a, "--%s", opt.name);
            Str description = opt.dst.summary;
            if (opt.dst.fmt.len) {
                description = APrintf(a, "(%s) %s", opt.dst.fmt, description);
            }
            APPEND_ARENA(a, out, ((Completion){
                .text = key,
                .display = key,
                .description = description,
            }));
        }
        for (i32 i = 0; i < om->shortOpts.len; i++) {
            OptKV opt = om->shortOpts.a[i];
            Str key = APrintf(a, "-%s", opt.name);
            Str description = opt.dst.summary;
            if (opt.dst.fmt.len) {
                description = APrintf(a, "(%s) %s", opt.dst.fmt, description);
            }
            APPEND_ARENA(a, out, ((Completion){
                .text = key,
                .display = key,
                .description = description,
            }));
        }
    } else if (StrHasPrefix(prefix, S("--"))) {
        OptKVs opts = om->longOpts;
        prefix = SUBSLICE(prefix, 2, prefix.len);

        for (i32 i = 0; i < opts.len; i++) {
            if (StrHasPrefix(opts.a[i].name, prefix)) {
                Str opt = APrintf(a, "--%s", opts.a[i].name);
                APPEND_ARENA(a, out, ((Completion){
                    .text = opt,
                    .display = opt,
                }));
            }
        }
    } else if (StrHasPrefix(prefix, S("-"))) {
        NOT_IMPLEMENTED();
    }

    return (T2(Completions, Freer)){ out, MkIface(ArenaFreer, a) };
}

static T2(Completions, Freer) scopeComplete(void *self, Strs words) {
    struct ScopeCompleter *sc = self;

    while (words.len > 1) {
        if (StrsIndex(SyModifiers, words.a[0]) < 0) {
            break;
        }
        words = SHIFT(words, 1);
    }

    if (words.len == 1) {
        T2(Completions, Freer) ret = ICALL(sc->fallback, Complete, words);
        Arena *a = ArenaFromFreer(ret._2);
        Completions out = ret._1;
        scopeMatchPrefix(a, LAST(words), sc->scope, &out);
        return (T2(Completions, Freer)){ out, MkIface(ArenaFreer, a) };
    }

    CmdRouter *cur = sc->scope;
    for (i32 i = 0; i < words.len-1; i++) {
        CmdName *entry = CmdRouterFind(cur, words.a[i]);
        if (entry == NULL) {
            if (i == 0) {
                return ICALL(sc->fallback, Complete, words);
            } else {
                return NoCompletions;
            }
        }
        OptMapper *om = CmdCastToOptMapper(entry->cmd);
        if (om) {
            return omComplete(om, SHIFT(words, i+1));
        }

        cur = CAST(entry->cmd, CmdRouterCmd);
        if (cur == NULL) {
            return NoCompletions;
        }
    }

    Arena *a = NewArena();
    Completions out = {};
    scopeMatchPrefix(a, LAST(words), cur, &out);
    return (T2(Completions, Freer)){ out, MkIface(ArenaFreer, a) };
}

IMPLEMENT_CUSTOM(CmdCompleter, ScopeCompleter, struct ScopeCompleter)
    .Complete = scopeComplete,
END_IMPLEMENT

/*
 * FileCompleter
 */

typedef struct {
    Arena *a;
    ZStr cwd;
    bool exec;
    Completions result;
} fileCompState;

static bool appendFileComp(void *self, int dirfd, ZStr name, ZStr fullpath) {
    fileCompState *state = self;

    Bytes copy = ARENA_MAKE_SLICE(state->a, Bytes, 0, fullpath.len+1);
    BytesWrite(&copy, StrToBytes(fullpath));

    if (dirfd > 0 && name.len > 0) {
        struct stat statbuf;
        if (!fstatat(dirfd, name.a, &statbuf, AT_SYMLINK_NOFOLLOW)) {
            if (S_ISDIR(statbuf.st_mode)) {
                APPEND_LOCAL(copy, '/');
            } else if (state->exec && faccessat(dirfd, name.a, X_OK, 0)) {
                return false;
            }
        }
    }

    Completion c = {
        .text = BytesToStr(copy),
        .display = BytesToStr(copy),
    };
    isize pos = StrLastIndexByte(fullpath, '/');
    if (pos != -1 && pos != copy.len - 1) {
        c.display = SHIFT(c.display, pos + 1);
    }
    APPEND_ARENA(state->a, state->result, c);
    return false;
}

static T2(Completions, Freer) fileComplete(void *self, Strs words) {
    struct FileCompleter *comp = self;

    Bytes path = ZBytes(NULL, 0);
    if (words.len > 0) {
        BytesWrite(&path, StrToBytes(LAST(words)));
    }
    XStrBytesAddEscape(&path, '*');
    Value pattern = MkXStrFromBytes(path);
    defer { VRelease(pattern); }

    fileCompState state = {
        .a = NewArena(),
        .cwd = VDirRef(comp->cwd),
        .exec = words.len <= 1,
    };
    FREE(VDirGlobEx(comp->cwd, pattern, appendFileComp, &state));
    if (state.result.len == 0) {
        FreeArena(state.a);
        return chainComplete(comp->fallback, words);
    }
    return (T2(Completions, Freer)){ state.result, MkIface(ArenaFreer, state.a) };
}

IMPLEMENT_CUSTOM(CmdCompleter, FileCompleter, struct FileCompleter)
    .Complete = fileComplete,
END_IMPLEMENT
