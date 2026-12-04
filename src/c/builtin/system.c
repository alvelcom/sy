// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

#include "core/ansiterm.h"
#include "core/buffered_io.h"
#include "core/bufread.h"
#include "core/defer.h"
#include "core/reflection.h"
#include "core/system.h"

#include "richtext/doc.h"

#include "vm/command.h"
#include "vm/type_dir_proto.h"
#include "vm/type_error.h"

#if defined(__MACH__) || defined(__FreeBSD__)
extern char **environ;
#endif

static Error closeFDJob(void *self) {
    int fd = (intptr_t)self;
    if (close(fd)) {
        return Errorf("close", "close: %w", LastErrNo());
    }
    return NoError;
}
IMPLEMENT_PROTO(Job, CloseFDJob, void);
IMPLEMENT_CUSTOM(Job, CloseFDJob, void)
    .selfTI = &fdTI,
    .Do = closeFDJob,
END_IMPLEMENT

Job MkFDCloserJob(int fd) {
    return MkIface(CloseFDJob, (void *)(intptr_t)fd);
}

struct pumpToFD {
    ThreadControl tc;

    Source src;
    int    dst; // FD

    VMStat *vmStat;
    Error   err;
};

void Close(int fd) {
    while (close(fd)) {
        int tmp = errno;
        if (tmp != EINTR) {
            break;
        }
        EPrintf("close(%d): %w\n", fd, ErrNo(tmp));
    }
}

static Error writeValue(Value CONSUME v, Bytes space, DirectWriter w) {
    space.len = 0;
    assert(space.cap > 16);
    struct BufferedWriter b = { space, w };
    Writer bw = MkIface(BufferedWriter, &b);

    defer { VRelease(v); }

    TRY(VTermWrite(v, bw));
    TRY(FPutLit("\n", bw));
    return ICALL(bw, Flush);
}

static Error writeBatch(Value CONSUME batch, Bytes space, DirectWriter w) {
    space.len = 0;
    assert(space.cap > 16);
    struct BufferedWriter b = { space, w };
    Writer bw = MkIface(BufferedWriter, &b);

    defer { VRelease(batch); }

    Value borrowed = VBorrow(batch);
    isize len = VLen(batch);
    for (isize i = 0; i < len; i++) {
        Value v = VIndexInt(borrowed, i);
        TRY(VTermWrite(v, bw));
        TRY(FPut(B("\n"), bw));
    }
    return ICALL(bw, Flush);
}

static void *pumpToFD(void *voidArg) {
    struct pumpToFD *arg = voidArg;
    ThisThread = &arg->tc;
    defer { ThreadControlDone(ThisThread); }
    defer { Close(arg->dst); }

    Bytes buf = LOCAL(Bytes, 32);
    SHOULD_PASS(FPrintf(
        MkIface(FixedBytesWriter, &buf),
        "pumpTo(%d)", arg->dst
    ));
    APPEND_LOCAL(buf, 0);
    ThreadSetName(BytesToStr(buf));

    defer { Close(arg->dst); };
    DirectWriter w = MkFDWriter(arg->dst);

    Bytes space = { aligned_alloc(16, 1024), 0, 1024 };
    defer { free(space.a); }

    while (!IsThreadCanceled()) {
        Value v;
        bool batch;
        if (arg->src.tab->NextBatch) {
            T2(Value, bool) ret = ICALL(arg->src, NextBatch);
            v = ret._1;
            batch = ret._2;
        } else {
            v = ICALL(arg->src, Next);
            batch = false;
        }

        Error err = AS(v, Error);
        if (err.tab) {
            arg->err = ErrSkip(err, ErrEOF);
            return NULL;
        }

        Reader br = AS(v, Reader);
        if (!br.tab) {
            Error err = (batch ? writeBatch : writeValue)(v, space, w);
            if (err.tab) {
                arg->err = err;
                return NULL;
            }
            continue;
        }

        while (!IsThreadCanceled()) {
            isize written = 0;
            Error err = ICALL(w, Write, *br.self, &written);
            if (written > 0) {
                READER_ADVANCE(br, written);
            }
            if (err.tab) {
                arg->err = err;
                return NULL;
            }

            if (br.self->len == 0) {
                err = ICALL(br, Fetch);
            }
            if (err.tab) {
                if (ErrEq(err, ErrEOF)) {
                    break;
                }
                arg->err = err;
                return NULL;
            }
        }
    }

    return NULL;
}

static Error pumpToFDJob(void *self) {
    struct pumpToFD *arg = self;
    defer { FreeThreadControl(&arg->tc); free(arg); }

    ThreadControlStop(&arg->tc, TSCancelled);
    pthread_join(arg->tc.tid, 0);

    arg->vmStat->userCPU   += arg->tc.usage.userCPU;
    arg->vmStat->systemCPU += arg->tc.usage.systemCPU;

    return ErrSkip(arg->err, ErrInterrupted);
}

struct pumpFromFD {
    ThreadControl tc;

    int    src; // FD
    Writer dst;

    VMStat *vmStat;
    Error   err;
};

static void *pumpFromFD(void *voidArg) {
    struct pumpFromFD *arg = voidArg;
    ThisThread = &arg->tc;
    defer { ThreadControlDone(ThisThread); }
    defer { Close(arg->src); }

    Bytes buf = LOCAL(Bytes, 32);
    SHOULD_PASS(FPrintf(
        MkIface(FixedBytesWriter, &buf),
        "pumpFrom(%d)", arg->src
    ));
    APPEND_LOCAL(buf, 0);
    ThreadSetName(BytesToStr(buf));

    char space[4096];
    struct BufferedReader r = {
        .r = MkFDForceReader(arg->src),
        .originalBuf = (Bytes){ space, 0, sizeof(space) },
    };

    arg->err = IOCopy(MkIface(BufferedReader, &r), arg->dst);
    return NULL;
}

static Error pumpFromFDJob(void *voidArg) {
    struct pumpFromFD *arg = voidArg;
    defer { FreeThreadControl(&arg->tc); free(arg); }

    ThreadControlStop(&arg->tc, TSCancelled);

    pthread_join(arg->tc.tid, 0);

    arg->vmStat->userCPU   += arg->tc.usage.userCPU;
    arg->vmStat->systemCPU += arg->tc.usage.systemCPU;

    return ErrSkip(arg->err, ErrInterrupted);
}

static int readerExtractFD(Reader br) {
    if (br.tab == &BufferedReader) {
        struct BufferedReader *buf = (void *)br.self;
        DirectReader r = buf->r;
        if (r.tab == &ANSITermDirectReader) {
            return ANSITermInFD(r.self);
        }
        if (r.tab == &FDDirectReader) {
            return (intptr_t)r.self;
        }
    }

    return -1;
}

static T2(int, Error) getSourceFD(
    Source s, Jobs *cleanBefore, Jobs *cleanAfter, VMStat *vmStat
) {
    if (s.tab == &EmptySource) {
        int fd = open("/dev/null", O_RDONLY | O_CLOEXEC);
        if (fd <= 0) {
            return (T2(int, Error)){
                -1, Errorf("open", "open /dev/null: %w", LastErrNo())
            };
        }

        APPEND_LOCAL(*cleanBefore, MkFDCloserJob(fd));
        return (T2(int, Error)){ fd };
    }

    if (s.tab == &ReaderSource) {
        int fd = readerExtractFD(*(Reader *)s.self);
        if (fd >= 0) {
            return (T2(int, Error)){ fd };
        }
    }

    int fds[2];
    if (pipe2(fds, O_CLOEXEC)) {
        Error err = LastErrNo();
        return (T2(int, Error)){
            -1, Errorf("pipe", "can't create a pipe: %w", err)
        };
    }
    if (fcntl(fds[1], F_SETFL, O_NONBLOCK)) {
        Error err = LastErrNo();
        close(fds[0]);
        close(fds[1]);
        return (T2(int, Error)){
            -1, Errorf("pipe", "can't create a pipe: %w", err)
        };
    }

    APPEND_LOCAL(*cleanBefore, MkFDCloserJob(fds[0]));
    struct pumpToFD *arg = NEW(*arg);
    *arg = (struct pumpToFD){
        .src = s,
        .dst = fds[1],
        .vmStat = vmStat,

    };
    InitThreadControl(&arg->tc);

    int code;
    if ((code = pthread_create(&arg->tc.tid, NULL, pumpToFD, arg))) {
        Close(fds[1]);
        return (T2(int, Error)){
            -1, Errorf("thread", "can't create a thread: %v", ErrNo(code))
        };
    }

    APPEND_LOCAL(*cleanAfter, MkFunc(Job, pumpToFDJob, arg));
    return (T2(int, Error)){ fds[0] };
}

static int directWriterExtractFD(DirectWriter w) {
    if (w.tab == &ANSITermOutWriter) {
        return ANSITermOutFD(w.self);
    }
    if (w.tab == &ANSITermErrWriter) {
        return ANSITermErrFD(w.self);
    }
    if (w.tab == &FDDirectWriter) {
        return (intptr_t)w.self;
    }
    return -1;
}

static T2(int, Error) getSinkFD(
    Sink *s, pid_t *pid, Jobs *cleanBefore, Jobs *cleanAfter, VMStat *vmStat
) {
    if (s->imp.tab == &EmptySinkImp) {
        int fd = open("/dev/null", O_WRONLY | O_CLOEXEC);
        if (fd <= 0) {
            return (T2(int, Error)){
                -1, Errorf("open", "open /dev/null: %w", LastErrNo())
            };
        }

        APPEND_LOCAL(*cleanBefore, MkFDCloserJob(fd));
        return (T2(int, Error)){ fd };
    }

    // If sink is some kind of wrapped file descriptor, just use the FD directly
    DirectWriter *dw = I2T(s->imp, DirectWriterSinkImp);
    if (dw) {
        int fd = directWriterExtractFD(*dw);
        if (fd >= 0) {
            return (T2(int, Error)){ fd };
        }
    }

    // Otherwise create a pipe and somehow move data around.
    // Pipes known to have two ends:
    //  - fds[1] for an external process to write to;
    //  - fds[0] for us to read from.
    int fds[2];
    if (pipe2(fds, O_CLOEXEC)) {
        return (T2(int, Error)){
            -1, Errorf("pipe", "can't create a pipe: %w", LastErrNo())
        };
    }
    if (fcntl(fds[0], F_SETFL, O_NONBLOCK)) {
        Close(fds[0]);
        Close(fds[1]);
        return (T2(int, Error)){
            -1, Errorf("pipe", "can't create a pipe: %w", LastErrNo())
        };
    }

    APPEND_LOCAL(*cleanBefore, MkFDCloserJob(fds[1]));
    if (SinkCanPutReader(s)) {
        const i32 size = 4096;
        char *space = aligned_alloc(size, size);
        struct {
            Freer2 f;
            struct BufferedReader r;
        } *group = NEW(*group);
        group->r = (struct BufferedReader){
            .r = MkFDReader(fds[0]),
            .originalBuf = (Bytes){ space, 0, size },
        };
        group->f[0] = MkFDCloser(fds[0]);
        group->f[1] = MkIface(MallocFreer, (void *)space);

        Error err = SinkPutReader(
            s,
            MkIface(BufferedReader, &group->r),
            MkIface(MallocFreer2, &group->f[0])
        );
        return (T2(int, Error)){ fds[1], err };
    }

    Writer w = MkIface(SinkWriter, s);
    struct pumpFromFD *arg = NEW(*arg);
    *arg = (struct pumpFromFD){
        .src = fds[0],
        .dst = w,
        .vmStat = vmStat,
    };
    InitThreadControl(&arg->tc);

    int code = pthread_create(&arg->tc.tid, NULL, pumpFromFD, arg);
    if (code) {
        Close(fds[0]);
        return (T2(int, Error)){
            -1, Errorf("thread", "can't create a thread: %v", ErrNo(code))
        };
    }
    APPEND_LOCAL(*cleanAfter, MkFunc(Job, pumpFromFDJob, arg));

    return (T2(int, Error)){ fds[1] };
}

static Error JobsRun(Jobs jobs) {
    Error out = {};
    for (i32 i = 0; i < jobs.len; i++) {
        Error err = ICALL(jobs.a[i], Do);
        out = ErrJoin(out, err);
    }
    return out;
}


bool globFound(void *self, ZStr path) {
    CStrs *list = self;
    Bytes buf = MAKE_SLICE(Bytes, 0, path.len + 1);
    BytesWrite(&buf, StrToBytes(path));
    APPEND(buf, '\0');
    APPEND(*list, buf.a);
    return false;
}

static Error glob(VM *vm, Value pattern, CStrs *list) {
    return VDirGlob(vm->cwd.v, pattern, globFound, list);
}

struct envAppend {
    Arena *arena;
    CStrs environ;
};
static Error envAppend(void *self, Value CONSUME name, Value CONSUME value) {
    struct envAppend *ea = self;
    if (!VIsStr(name)) {
        return Errorf(
            "system", "$env[%v]: name must be a string, not %s",
            MkIface(ValueTI, &name), VTypeName(name)
        );
    }
    if (StrIndexByte(VStrRef(&name), '=') >= 0) {
        return Errorf(
            "system", "$env[%q]: name shouldn't have '='", VStrRef(&name)
        );
    }
    if (StrIndexByte(VStrRef(&name), '\0') >= 0) {
        return Errorf(
            "system", "$env[%q]: name shouldn't have '\0'", VStrRef(&name)
        );
    }

    ArenaBytes line = { {}, ea->arena };
    Writer w = MkIface(ArenaBytesWriter, &line);
    TRY(FPuts(VStrRef(&name), w));
    TRY(FPutLit("=", w));
    TRY(VStrRawWrite(value, w));
    TRY(FPutLit("\0", w));

    APPEND_LOCAL(ea->environ, line.buf.a);
    return NoError;
}

static Error createEnv(Arena *a, Value vmEnv, CStrs *result) {
    assert(result->a == NULL);

    if (!VIsMap(vmEnv)) {
        return Errorf(
            "system",
            "$env is broken: it must be a map, not %s",
            VTypeName(vmEnv)
        );
    }
    struct envAppend envAppender = {
        .arena = a,
        .environ = ARENA_MAKE_SLICE(a, CStrs, 0, VLen(vmEnv) + 1),
    };
    TRY(VIterate2(
        VBorrow(vmEnv),
        MkFunc(KeyValueIterator, envAppend, &envAppender)
    ));
    APPEND_LOCAL(envAppender.environ, NULL);
    *result = envAppender.environ;

    return NoError;
}

static void child(
    int stdin, int stdout, int stderr,
    const char *dir,
    char *argv[],
    char *env[],
    int statusPipe
) {
    int code = 0;
    // response contains a binary errno code followed by a message
    Bytes response = {};
    BytesWrite(&response, (Bytes){ (void *)&code, sizeof(code) });

    errno = 0;
    dup2(stdin, 0);
    dup2(stdout, 1);
    dup2(stderr, 2);
    if (errno) {
        code = errno;
        BytesWrite(&response, B("can't duplicate file descriptors"));
        goto reportError;
    }

    environ = env;

    fcntl(0, F_SETFL, fcntl(0, F_GETFL, 0) & ~O_NONBLOCK);
    fcntl(1, F_SETFL, fcntl(1, F_GETFL, 0) & ~O_NONBLOCK);
    fcntl(2, F_SETFL, fcntl(2, F_GETFL, 0) & ~O_NONBLOCK);
    if (errno) {
        code = errno;
        BytesWrite(&response, B("can't setup file descriptors"));
        goto reportError;
    }

    if (
        sigaction(SIGPIPE, &(struct sigaction){ .sa_handler = SIG_DFL }, NULL)
        ||
        sigaction(SIGINT, &(struct sigaction){ .sa_handler = SIG_DFL }, NULL)
        ||
        sigaction(SIGUSR1, &(struct sigaction){ .sa_handler = SIG_DFL }, NULL)
        ||
        sigaction(SIGTERM, &(struct sigaction){ .sa_handler = SIG_DFL }, NULL)
    ) {
        code = errno;
        BytesWrite(&response, B("can't change signal handlers"));
        goto reportError;
    }

    if (chdir(dir)) {
        code = errno;
        FPrintf(MkIface(BytesWriter, &response), "can't change directory to %zq", dir);
    }
    execvp(argv[0], argv);
    code = errno;
    FPrintf(MkIface(BytesWriter, &response), "can't run %zq", argv[0]);

reportError:
    // write in a single call to avoid tear ups
    memcpy(response.a, &code, sizeof(code));
    write(statusPipe, response.a, response.len);
    _exit(1);
}

static Error createArgv(VM *vm, CStrs *result) {
    CStrs argv = *result;
    Error err = {};
    for (;;) {
        Value v = VMArgsPop(vm, 0);
        if (VType(v) == VEnd) {
            break;
        }
        defer { VRelease(v); }

        if (VType(v) == VXStr) {
            i32 before = argv.len;
            TRY(glob(vm, v, &argv));
            if (before == argv.len) {
                err = Errorf(
                    "glob", "no matches found: %v",
                    MkIface(ValueStrRawFormatter, &v)
                );
            }
        } else {
            Bytes buf = {};
            err = VStrRawWrite(v, MkIface(BytesWriter, &buf));
            APPEND(buf, '\0');
            APPEND(argv, buf.a);
        }
        if (err.tab) {
            break;
        }
    }

    APPEND(argv, NULL);
    argv.len--;
    *result = argv;

    if (err.tab == NULL && argv.len == 0) {
        return Errorf("system", "no arguments provided -- nothing to execute");
    }
    return err;
}

static Error commandArgvDocInner(void *self, RichBlock b) {
    Strs *argv = self;
    for (i32 i = 0; i < argv->len; i++) {
        TRY(RichPrint(b, S(" "), NO_BREAK, argv->a[i]));
    }
    return RichPrint(b, "\n");
}
static Error commandArgvDoc(void *self, RichBlock b) {
    i32 indent = 2;
    TRY(RichPrint(b, S("Executed command:")));
    return DumpInRichBlock(
        b, MkIface(IndentStyle, &indent),
        MkFunc(Doc, commandArgvDocInner, self)
    );
}

static Error enrichError(Error err, CStrs argv) {
    Arena *a = NewArena();
    Strs escaped = ARENA_MAKE_SLICE(a, Strs, argv.len, argv.len);
    Bytes buf = {};
    defer { free(buf.a); }

    for (i32 i = 0; i < argv.len; i++) {
        buf.len = 0;
        SHOULD_PASS(ShellEscapeBytes(
            StrToBytes(InplaceStr(argv.a[i])), true,
            MkIface(BytesWriter, &buf)
        ));

        escaped.a[i] = StrCopy(a, BytesToStr(buf));
    }

    ARENA_NEW(a, Strs, out) escaped;

    return ErrorAttachDoc(
        err, MkFunc(Doc, commandArgvDoc, out), MkIface(ArenaFreer, a)
    );
}

static Error systemRun(void *self, VM *vm) {
    defer { VMArgsRestore(vm); }
    if (IsThreadCanceled()) {
        return ErrInterrupted;
    }

    CStrs argv = {};
    defer {
        for (i32 i = 0; i < argv.len; i++) {
            free(argv.a[i]);
        }
        free(argv.a);
    }
    TRY(createArgv(vm, &argv));

    Arena a = {};
    defer { FreeArena(&a); }
    CStrs envs = {};
    TRY(createEnv(&a, vm->env.v, &envs));

    Jobs beforeWait = LOCAL(Jobs, 10);
    Jobs afterWait  = LOCAL(Jobs, 10);

    pid_t pid = -1;
    int statusPipe[2] = {};
    if (pipe2(statusPipe, O_CLOEXEC | O_NONBLOCK)) {
        Error err = LastErrNo();
        return Errorf("pipe", "can't create a pipe: %w", err);
    }
    defer { close(statusPipe[0]); }
    APPEND_LOCAL(beforeWait, MkFDCloserJob(statusPipe[1]));

    T2(int, Error) in = getSourceFD(vm->in,  &beforeWait, &afterWait, &vm->stat);
    T2(int, Error) out = getSinkFD(&vm->out, &pid, &beforeWait, &afterWait, &vm->stat);
    T2(int, Error) err_ = getSinkFD(&vm->err,&pid, &beforeWait, &afterWait, &vm->stat);

    Error errJoin = ErrJoin3(in._2, out._2, err_._2);
    if (errJoin.tab) {
        return JOIN_ERRORS(errJoin, JobsRun(beforeWait), JobsRun(afterWait));
    }

    vm->stat.extExecs += 1;
    pid = Fork();
    switch (pid) {
    default:
        break;
    case 0:
        child(
            in._1, out._1, err_._1, VDirRef(vm->cwd.v).a,
            argv.a, envs.a, statusPipe[1]
        );
        PANICF("not reachable");
    case -1:
        Error err = LastErrNo();
        return JOIN_ERRORS(
            Errorf("fork", "can't fork to start a new process: %v\n", err),
            JobsRun(beforeWait),
            JobsRun(afterWait)
        );
    };

    Error beforeErr = JobsRun(beforeWait);

    struct rusage usage = {};
    int status = 0;
    Error waitErr = WaitPID(pid, &status, &usage);
    if (waitErr.tab) {
        return ErrJoin3(waitErr, beforeErr, JobsRun(afterWait));
    }

    vm->stat.userCPU   += timevalToDuration(usage.ru_utime);
    vm->stat.systemCPU += timevalToDuration(usage.ru_stime);

    Error execErr = NoError;
    Bytes statusBuf = LOCAL(Bytes, 128);
    Error statusErr = ICALL(MkFDReader(statusPipe[0]), Read, &statusBuf, 0);
    if (statusErr.tab == NULL && !ErrEq(statusErr, ErrEOF)) {
        assert(statusBuf.len >= sizeof(i32));
        int code = *(int *)(void *)statusBuf.a;
        Error err = ErrNo(code);
        Bytes msg = SUBSLICE(statusBuf, sizeof(code), statusBuf.len);
        execErr = Errorf("exec", "%ys: %w", msg, err);
    } else if (!statusErr.tab) {
        FREE(statusErr);
    }

    if (status != 0 && execErr.tab == NULL) {
        if (WIFEXITED(status)) {
            execErr = Errorf(
                "system", "%zs exited with code %d",
                argv.a[0], WEXITSTATUS(status)
            );
        } else if (WIFSIGNALED(status)) {
            int signal = WTERMSIG(status);
            if (signal != SIGPIPE) {
                execErr = Errorf(
                    "system", "%zs was terminated by %v",
                    argv.a[0], SignalErr(signal)
                );
            }
        } else {
            execErr = Errorf("system", "%zs has been cooked", argv.a[0]);
        }
        if (argv.len > 1) {
            execErr = enrichError(execErr, argv);
        }
    }
    return ErrJoin3(execErr, beforeErr, ErrSkip(JobsRun(afterWait), ErrEnough));
}

TYPE_INFO_EMPTY_IFACE(SystemCmd);


const OptMapper SystemOpts = {
    .name = S("system"),
    .summary = S("execute an OS command"),
    .frame = { -1, 0 },
    .chain.cmd = MkFuncEx(Cmd, systemRun, Empty, NULL),
    .chain.fake = CONST_SLICE(ArgDsts,
        { .name = S("command") },
    ),
    .chain.elipsis = &(ArgDst){ .name = S("args") },
    .leaveElipsis = true,
};

Cmd CmdSystem = MkIface(OptMapperCmd, (OptMapper *)&SystemOpts);
