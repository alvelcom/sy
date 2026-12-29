// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include <nsync.h>
#include <pthread.h>

#include "core/interface.h"

typedef struct {
    nsync_mu mu;
} NSyncMu;

typedef NSyncMu *NSyncMuPtr;

typedef struct {
    nsync_cv cv;
} NSyncCV;
typedef NSyncCV *NSyncCVPtr;

typedef nsync_note    NSyncNote;
typedef nsync_counter NSyncCounter;

TYPE_INFO_PROTO(NSyncMuPtr);
TYPE_INFO_PROTO(NSyncCVPtr);
TYPE_INFO_PROTO(NSyncNote);
TYPE_INFO_PROTO(NSyncCounter);

typedef struct nsync_waitable_s  NSyncWaitable;
typedef struct nsync_waitable_s *NSyncWaitablePtr;
DEFINE_SLICE(NSyncWaitable *, NSyncWaitables);
TYPE_INFO_PROTO(NSyncWaitablePtr);
TYPE_INFO_PROTO(NSyncWaitables);

static inline i32 NSyncWait(NSyncWaitables w) {
    return nsync_wait_n(0, 0, 0, nsync_time_no_deadline, w.len, w.a);
}

static inline NSyncNote NewNSyncNote(NSyncNote parent) {
    return nsync_note_new(parent, nsync_time_no_deadline);
}

extern sigset_t cancelSigSet;

enum ThreadStatus : u8 { 
    TSRunning   = 0, // thread is not cancelled
    TSUserINT   = 1, // user hit ^c, which caused SIGINT for all foreground
                     // processes, so just wait for them to stop
    TSCancelled = 2, // send SIGTERM and wait for process to stop 
    TSForceStop = 3, // send SIGKILL and move on
    TSStopped   = 4,
};

typedef struct ThreadUsage {
    duration userCPU, systemCPU;
} ThreadUsage;
TYPE_INFO_PROTO(ThreadUsage);

typedef struct ThreadControl {
    atomic enum ThreadStatus status;
    volatile bool inDefer;

    pthread_t tid;

    NSyncNote stop;
    NSyncNote forceStop;
    NSyncNote stopped;

    ThreadUsage usage;
} ThreadControl;
TYPE_INFO_PROTO(ThreadControl);

extern thread_local ThreadControl *ThisThread;

void InitThreadControl(ThreadControl *tc);
void FreeThreadControl(ThreadControl *tc);
void ThreadControlReset(ThreadControl *tc);
IMPLEMENT_PROTO(Freer, ThreadControlFreer, ThreadControl);

void ThreadControlStop(ThreadControl *tc, enum ThreadStatus how);
void ThreadControlDone(ThreadControl *tc);
void ThreadControlWait(ThreadControl *tc);

static always_inline bool IsThreadCanceled() {
    ThreadControl *tc = ThisThread;
    if (!tc) {
        return false;
    }
    if (likely(!tc->inDefer)) {
        return tc->status != 0;
    } else {
        return tc->status >= TSForceStop;
    }
}

static always_inline NSyncNote ThreadStopNote() {
    assert(ThisThread);
    return ThisThread->inDefer ? ThisThread->forceStop : ThisThread->stop;
}

static always_inline bool IsThreadForceStopped() {
    ThreadControl *tc = ThisThread;
    return tc && tc->status == TSForceStop;
}

void InstallCancelHandlers(ThreadControl *main);
void RemoveCancelHandlers();

ThreadUsage ThreadGetUsage();
void ThreadSetName(ZStr name);

struct rusage;
Error WaitPID(pid_t pid, bool background, int *status, struct rusage *usage);

static inline void NSyncMuLock(NSyncMu *mu) {
    nsync_mu_lock(&mu->mu);
}
static inline void NSyncMuUnlock(NSyncMu *mu) {
    nsync_mu_unlock(&mu->mu);
}
static inline void NSyncMuRLock(NSyncMu *mu) {
    nsync_mu_rlock(&mu->mu);
}
static inline void NSyncMuRUnlock(NSyncMu *mu) {
    nsync_mu_runlock(&mu->mu);
}

static inline void NSyncCVBroadcast(NSyncCV *cv) {
    nsync_cv_broadcast(&cv->cv);
}
static inline void NSyncCVWait(NSyncCV *cv, NSyncMu *mu, NSyncNote note) {
    nsync_cv_wait_with_deadline(&cv->cv, &mu->mu, nsync_time_no_deadline, note);
}

