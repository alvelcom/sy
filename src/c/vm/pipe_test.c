// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <pthread.h>

#include "testing/testing_value.h"

#include "core/defer.h"
#include "core/freer.h"

#include "vm/stream.h"

void TestPipe_1Thread() {
    PipeItem _i[4];
    Pipe pipe = InitPipe(4, _i, NoFreer);
    Pipe *p = &pipe;

    PipeSinkImp.Put(p, MkInt(1));
    PipeSinkImp.Put(p, MkInt(2));
    PipeSinkImp.Put(p, MkInt(3));

    ExpectValueEqual(PipeSource.Next(p), MkInt(1));
    ExpectValueEqual(PipeSource.Next(p), MkInt(2));
    ExpectValueEqual(PipeSource.Next(p), MkInt(3));

    PipeSinkImp.Put(p, MkInt(4));
    PipeSinkImp.Put(p, MkInt(5));
    PipeSinkImp.Put(p, MkInt(6));
    PipeSinkImp.Put(p, MkInt(7));

    ExpectValueEqual(PipeSource.Next(p), MkInt(4));
    ExpectValueEqual(PipeSource.Next(p), MkInt(5));
    ExpectValueEqual(PipeSource.Next(p), MkInt(6));
    ExpectValueEqual(PipeSource.Next(p), MkInt(7));
}

static void *threadA(void *arg) {
    ThreadControl tc;
    InitThreadControl(&tc);
    ThisThread = &tc;
    defer { FreeThreadControl(&tc); }

    Pipe *p = arg;
    for (i32 i = 0; i < 100; i++) {
        duration writeWait = rand() % 1024;
        NanoSleep(writeWait * Microsecond);
        PipeSinkImp.Put(p, MkInt(i));
    }
    return 0;
}
static void *threadB(void *arg) {
    ThreadControl tc;
    InitThreadControl(&tc);
    ThisThread = &tc;
    defer { FreeThreadControl(&tc); }

    Pipe *p = arg;
    for (i32 i = 0; i < 100; i++) {
        duration readWait = rand() % 1024;
        NanoSleep(readWait * Microsecond);
        ExpectValueEqual(PipeSource.Next(p), MkInt(i));
    }
    return 0;
}

void TestPipe_2Threads() {
    PipeItem _i[4];
    Pipe pipe = InitPipe(4, _i, NoFreer);
    Pipe *p = &pipe;

    pthread_t a, b;
    pthread_create(&a, NULL, threadA, p);
    pthread_create(&b, NULL, threadB, p);

    pthread_join(a, NULL);
    pthread_join(b, NULL);
}

void TestPipe_bufReader() {
    PipeItem _i[4];
    Pipe pipe = InitPipe(4, _i, NoFreer);
    Pipe *p = &pipe;

    Reader br = MkIface(StrReader, &((struct StrReader){
        .s = S("What is that string again?"),
    }));
    PipeSinkImp.PutReader(p, br, NoFreer);
    PipeSinkImp.Put(p, MkBool(true));

    Value v = PipeSource.Next(p);
    if (v.tag != VTIface) {
        Fail("Should have been an interface");
        return;
    }
    Reader r = AS(v, Reader);
    Bytes buf = LOCAL(Bytes, 64);
    ExpectNoError(ICALL(r, Read, &buf));

    ExpectStrHasPrefix(BytesToStr(buf), S("What is that"));
}
