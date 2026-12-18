// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <pthread.h>

#include "core/sync.h"

#include "vm/command.h"
#include "richtext/doc.h"

#include "builtin/formatters.h"

static struct {
    NSyncMu mu;
    NSyncCV cv;

    i32 limit;
} jobsGlobal = {
    .limit = 8,
};

struct job {
    bool used;

    ThreadControl tc;
    VM    vm;
    Value func;


    i32 tokenSpace;
    i32 *vmJobToken;

    Value result;
    Error err;
};

static i32 canSpawnMore(i32 *vmJobToken) {
    NSyncMuLock(&jobsGlobal.mu);
    defer { NSyncMuUnlock(&jobsGlobal.mu); }

    if (vmJobToken && *vmJobToken > 0) {
        (*vmJobToken)--;
        return 2;
    }
    if (jobsGlobal.limit > 0) {
        jobsGlobal.limit--;
        return 1;
    }
    return 0;
}

static void despawn(i32 *vmJobToken) {
    NSyncMuLock(&jobsGlobal.mu);
    defer { NSyncMuUnlock(&jobsGlobal.mu); }

    if (vmJobToken && *vmJobToken == 0) {
        *vmJobToken = 1;
    } else {
        jobsGlobal.limit++;
    }
}

static void *jobThread(void *self) {
    struct job *job = self;
    ThisThread = &job->tc;

    ThreadSetName(S("job"));

    VM *vm = &job->vm;
    defer {
        ThreadControlDone(ThisThread);
        VMLeave(vm);
        VRelease(job->func);
        FreeVM(vm);
    };

    Capture capture = {};

    VMArgsSave(vm, 0);

    vm->out.imp = MkIface(CaptureSinkImp, &capture);
    job->err = VCall(vm, job->func);
    ExValues results = CaptureClose(&capture);
    defer { free(results.a); }
    if (job->err.tab) {
        MCleanAll(E2Ms(results));
        return NULL;
    }

    Values list = ZValues(vm->zone, 1 + ExValuesLen(results));
    ExValuesAppend(vm->zone, &list, results);
    job->result = MkListFromValues(list);
    VSEEN(job->result, CODE_LOCATION);

    return NULL;
}

static Error spawn(struct job *job, VM *parent, Value CONSUME func) {
    InitThreadControl(&job->tc);
    VMNewThread(&job->vm, parent);
    job->vm.err.imp = parent->err.imp;
    if (parent->err.arc) {
        job->vm.err.arc = ARCClone(parent->err.arc);
    }

    job->tokenSpace = 1;
    job->vm.jobToken = &job->tokenSpace;

    job->vm.fakePC = VMCallerLocation(parent);
    VMEnter(&job->vm, 0);

    job->func = func;
    job->result = MkNull;
    job->err = NoError;

    i32 code = pthread_create(&job->tc.tid, NULL, jobThread, job);
    if (code) {
        return Errorf("jobs", "can't create a thread: %v", ErrNo(code));
    }

    return NoError;
}

#define SLOTS 8
#define TODO_WAIT NanoSleep(10 * Millisecond)
static Error jobsRun(void *self, VM *vm) {
    defer { VMLeave(vm); }

    struct job slots[SLOTS] = {};

    Error err = {};
    for (;;) {
        Value func = SourceNext(vm->zone, &vm->in);
        err = AS(func, Error);
        if (err.tab) {
            err = ErrSkip(err, ErrInterrupted);
            err = ErrSkip(err, ErrEOF);
            goto done;
        }

        i32 freePos = SLOTS;
        i32 spawnType;
        for (;;) {
            if (IsThreadCanceled()) {
                VRelease(func);
                goto done;
            }

            for (i32 i = 0; i < SLOTS; i++) {
                if (!slots[i].used) {
                    freePos = MIN(freePos, i);
                    continue;
                }
                if (slots[i].tc.status == TSStopped) {
                    ThreadControlWait(&slots[i].tc);
                    pthread_join(slots[i].tc.tid, NULL);
                    VMStatAdd(&vm->stat, slots[i].vm.stat);
                    FreeThreadControl(&slots[i].tc);

                    despawn(vm->jobToken);

                    slots[i].used = false;
                    freePos = MIN(freePos, i);

                    VSEEN(slots[i].result, CODE_LOCATION);
                    if (slots[i].err.tab) {
                        err = slots[i].err;
                        VRelease(func);
                        goto done;
                    } 
                    err = SinkPut(&vm->out, slots[i].result);
                    if (err.tab) {
                        VRelease(func);
                        goto done;
                    }
                }
            }
            if (freePos == SLOTS) {
                TODO_WAIT;
                continue;
            } 
            spawnType = canSpawnMore(vm->jobToken);
            if (!spawnType) {
                TODO_WAIT;
                continue;
            }
            break;
        }

        slots[freePos].used = true;
        slots[freePos].vmJobToken = spawnType == 2 ? vm->jobToken : NULL;
        err = spawn(&slots[freePos], vm, func);
    }

done:
    
    bool hasRunning = true;
    while (hasRunning) {
        hasRunning = false;
        for (i32 i = 0; i < SLOTS; i++) {
            if (!slots[i].used) {
                continue;
            }

            switch (slots[i].tc.status) {
            default: {
                hasRunning = true;
                if (IsThreadForceStopped()) {
                    ThreadControlStop(&slots[i].tc, TSForceStop);
                }
                break;
            }
            case TSForceStop: {
                hasRunning = true;
                break;
            }
            case TSRunning: {
                hasRunning = true;
                if (IsThreadForceStopped()) {
                    ThreadControlStop(&slots[i].tc, TSForceStop);
                } else if (IsThreadCanceled()) {
                    ThreadControlStop(&slots[i].tc, TSCancelled);
                }
                break;
            }

            case TSStopped: {
                ThreadControlWait(&slots[i].tc);
                pthread_join(slots[i].tc.tid, NULL);
                VMStatAdd(&vm->stat, slots[i].vm.stat);
                FreeThreadControl(&slots[i].tc);

                despawn(vm->jobToken);
                slots[i].used = false;

                if (slots[i].err.tab) {
                    err = ErrJoin(err, slots[i].err);
                    VRelease(slots[i].result);
                    continue;
                } 

                VSEEN(slots[i].result, CODE_LOCATION);

                Error outErr = SinkPut(&vm->out, slots[i].result);
                if (outErr.tab) {
                    err = ErrJoin(err, ErrSkip(outErr, ErrEnough));
                }
            }
            }
        }
        if (hasRunning) {
            TODO_WAIT;
            continue;
        }
    }

    return err;
}

TYPE_INFO_EMPTY_IFACE(JobsRunCmd);
IMPLEMENT_CUSTOM(Cmd, jobsRunCmd, Empty)
    .selfTI = &JobsRunCmdEmptyTI,
    .Run = jobsRun,
END_IMPLEMENT

#define DSC \
    "This command takes functions from the input stream and executes them in parallel. " \
    "Result of each job (the output stream) is collected in a list and returned when the job is completed. " \
    "Result lists order matches the incoming job order, i.e. if the second job completes before the first job, then the output of the second job will be delayed until the first one is done.\n\n" \
    "If any of the jobs has an error, all other jobs are cancelled and the error is propagated upwards. The error stream is not captured and all jobs share it.\n\n" \
    "The maximal level of parallelism is currently hardcoded to 8.\n"

OptMapper JobsRunOpts = {
    .name = S("jobs run"),
    .summary = S("run provided commands in parallel"),
    .description = MkIface(StrDoc, &S(DSC)),
    .frame = { 0, 0 },
    .chain.cmd = { &jobsRunCmd },
};
