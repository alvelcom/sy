// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov


#include <errno.h>
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <sys/resource.h>
#include <sys/wait.h>

#include "core/defer.h"
#include "core/error.h"
#include "core/fmt.h"
#include "core/sync.h"

thread_local ThreadControl *ThisThread;
sigset_t cancelSigSet;

static ThreadControl *mainThread;

#if !defined(__MACH__)

    ThreadUsage ThreadGetUsage() {
        struct rusage usage = {};
        int ret = getrusage(RUSAGE_THREAD, &usage);
        assert(ret == 0);
        return (ThreadUsage){
            .userCPU   = timevalToDuration(usage.ru_utime),
            .systemCPU = timevalToDuration(usage.ru_stime),
        };
    }

    void ThreadSetName(ZStr name) {
        pthread_setname_np(pthread_self(), name.a);
    }

#else
#   include <mach/mach.h>
#   include <mach/thread_info.h>

    ThreadUsage ThreadGetUsage() {
        struct thread_basic_info info;
        mach_msg_type_number_t count = THREAD_BASIC_INFO_COUNT;

        kern_return_t ret = thread_info(
            mach_thread_self(), THREAD_BASIC_INFO, (thread_info_t)&info, &count
        );
        assert(ret == KERN_SUCCESS);
        return (ThreadUsage){
            .userCPU =
                info.user_time.seconds*Second +
                info.user_time.microseconds*Microsecond,
            .systemCPU =
                info.system_time.seconds*Second +
                info.system_time.microseconds*Microsecond,
        };
    }

    void ThreadSetName(ZStr name) {
        pthread_setname_np(name.a);
    }

#endif

void InitThreadControl(ThreadControl *tc) {
    *tc = (ThreadControl){
        .stop      = NewNSyncNote(NULL),
        .forceStop = NewNSyncNote(NULL),
        .stopped   = NewNSyncNote(NULL),
        .status    = TSRunning,
    };
}

void FreeThreadControl(ThreadControl *tc) {
    nsync_note_free(tc->stop);
    nsync_note_free(tc->forceStop);
    nsync_note_free(tc->stopped);
}

void ThreadControlReset(ThreadControl *tc) {
    pthread_t tid = tc->tid;
    FreeThreadControl(tc);
    InitThreadControl(tc);
    tc->tid = tid;
}

static void freeThreadControl(void *self) { FreeThreadControl(self); }

IMPLEMENT(Freer, ThreadControl)
    .Free = freeThreadControl,
END_IMPLEMENT

void ThreadControlStop(ThreadControl *tc, enum ThreadStatus how) {
    if (how < tc->status) {
        return;
    }

    switch (how) {
    case TSUserINT:
    case TSCancelled:
        tc->status = how;
        nsync_note_notify(tc->stop);
        pthread_kill(tc->tid, SIGUSR1);
        break;

    case TSForceStop:
        tc->status = how;
        nsync_note_notify(tc->stop);
        nsync_note_notify(tc->forceStop);
        pthread_kill(tc->tid, SIGUSR1);
        break;

    case TSRunning:
        Panicf("ThreadControlStop: bad argument: TSRunning");

    case TSStopped:
        Panicf("ThreadControlStop: bad argument: TSStopped");
    }
}

void ThreadControlDone(ThreadControl *tc) {
    tc->usage = ThreadGetUsage();
    tc->status = TSStopped;
    nsync_note_notify(tc->stopped);
}

static bool tcWait(NSyncNote note, ThreadControl *tc) {
    NSyncWaitable *list[2] = {
        &(NSyncWaitable){ note,        &nsync_note_waitable_funcs },
        &(NSyncWaitable){ tc->stopped, &nsync_note_waitable_funcs },
    };
    switch (nsync_wait_n(0, 0, 0, nsync_time_no_deadline, 2, list)) {
    case 0:
        ThreadControlStop(tc, ThisThread->status);
        return false;
    case 1:
        return true;
    default:
        Panicf("ThreadControlWait: sync error");
    }

}

void ThreadControlWait(ThreadControl *tc) {
    if (tcWait(ThisThread->stop, tc)) {
        return;
    }
    if (tcWait(ThisThread->forceStop, tc)) {
        return;
    }
    nsync_note_wait(tc->stopped, nsync_time_no_deadline);
}

static void cancelHandler(int signal) {}
static void termHandler(int signal)   { ThreadControlStop(mainThread, TSCancelled); }
static void intHandler(int signal) { 
    static monotonic lastHits[3];
    lastHits[0] = lastHits[1];
    lastHits[1] = lastHits[2];
    lastHits[2] = NOW();
    if ((duration)(lastHits[2] - lastHits[0]) < 500 * Millisecond) {
        fprintf(stderr, "\nsysh: FORCE STOP\n");
        ThreadControlStop(mainThread, TSForceStop);
    } else {
        ThreadControlStop(mainThread, TSUserINT);
    }
}


static struct sigaction oldUSR1, oldINT, oldTERM;
void InstallCancelHandlers(ThreadControl *main) {
    mainThread = main;

    sigaction(SIGUSR1, &(struct sigaction){ .sa_handler = cancelHandler }, &oldUSR1);
    sigaction(SIGINT,  &(struct sigaction){ .sa_handler = intHandler },    &oldINT);
    sigaction(SIGTERM, &(struct sigaction){ .sa_handler = termHandler },   &oldTERM);

    pthread_sigmask(0, NULL, &cancelSigSet);

    sigset_t cur;
    sigemptyset(&cur);
    sigaddset(&cur, SIGUSR1);
    pthread_sigmask(SIG_BLOCK, &cur, NULL);
}

void RemoveCancelHandlers() {
    pthread_sigmask(SIG_SETMASK, &cancelSigSet, NULL);
    sigaction(SIGUSR1, &oldUSR1, NULL);
    sigaction(SIGINT,  &oldINT,  NULL);
    sigaction(SIGTERM, &oldTERM, NULL);

    sigset_t sigUSR1;
    sigemptyset(&sigUSR1);
    sigaddset(&sigUSR1, SIGUSR1);
    if (sigpending(&sigUSR1)) {
        int sig;
        sigwait(&sigUSR1, &sig);
    }
}

Error WaitPID(pid_t pid, int *status, struct rusage *usage) {
    for (;;) {
        pid_t result = wait4(pid, status, WNOHANG, usage);
        if (result > 0) {
            return NoError;
        }

        switch (ThisThread->status) {
        case TSRunning:   break;
        case TSUserINT:   break;
        case TSCancelled: kill(pid, SIGTERM); break;
        case TSForceStop: kill(pid, SIGKILL); break;
        case TSStopped:   Panicf("WaitPID: bad thread state: TSStopped");
        }

        /*
         * This is not race safe, but it looks like there is no good
         * portable way to do so: a cancellation might happen right after
         * pthread_sigmask is done, SIGUSR1 will be wasted, waitpid will
         * block, and there will be no one to kill the process.
         *
         * TODO: switch to pidfd on Linux and pdfork/kqueue on BSD.
         */
        sigset_t originalSigSet;
        pthread_sigmask(SIG_SETMASK, &cancelSigSet, &originalSigSet);
        result = wait4(pid, status, 0, usage);
        int err = errno;
        pthread_sigmask(SIG_SETMASK, &originalSigSet, NULL);

        if (result > 0) {
            return NoError;
        }
        if (err != EINTR) {
            return Errorf("waitpid", "waitpid(%zd): %w", (intptr_t)pid, ErrNo(err));
        }    
    }
}

