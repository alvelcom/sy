// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/freer.h"

#include "core/reflection.h"
#include "testing/testing.h"

struct TestFreer {
    bool freed;
};

TYPE_INFO_FIELDS_(TestFreer, struct TestFreer)
    TIFIELD(struct TestFreer, freed, &boolTI),
END_TYPE_INFO_FIELDS

static void testFree(void *self) {
    struct TestFreer *f = self;
    assert(f);
    assert(f->freed == false);
    f->freed = true;
}

IMPLEMENT_PROTO(Freer, TestFreer, struct TestFreer);
IMPLEMENT_CUSTOM(Freer, TestFreer, struct TestFreer)
    .selfTI = &TestFreerTI,
    .Free = testFree,
END_IMPLEMENT

void TestMallocFreer_StrBuf() {
    struct {
        StrBuf sb;
        char space[128];
    } *g = malloc(sizeof(*g));

    g->sb = (StrBuf) {.a = g->space, .len = 0, .cap = sizeof(g->space)};

    Freer f = MkIface(MallocFreer, (void *)g);

    PRINTI(f);
    FREE(f);
}

void TestMallocFreer1() {
    Freer *inner = malloc(sizeof(Freer));
    *inner = (Freer){};
    Freer outer = MkIface(MallocFreer1, inner);
    PRINTI(outer);
    FREE(outer);
}

void TestMallocFreer2() {
    Freer *inner = malloc(2*sizeof(Freer));
    inner[0] = (Freer){};
    inner[1] = (Freer){};
    Freer outer = MkIface(MallocFreer2, inner);
    PRINTI(outer);
    FREE(outer);
}

void TestMallocFreer3() {
    Freer *inner = malloc(3*sizeof(Freer));
    inner[0] = (Freer){};
    inner[1] = (Freer){};
    inner[2] = (Freer){};
    Freer outer = MkIface(MallocFreer3, inner);
    PRINTI(outer);
    FREE(outer);
}

void TestARC() {
    struct TestFreer tst = {};

    ARC1 arc = MkARC(false, 1);
    arc.f0 = MkIface(TestFreer, &tst);
    Freer f = MkIface(ARCFreer, &arc.arc);

    ARC *arc2 = ARCClone(&arc.arc);
    Freer f2 = MkIface(ARCFreer, arc2);

    ARC *arc3 = ARCClone(&arc.arc);
    Freer f3 = MkIface(ARCFreer, arc3);

    if (ExpectISizeEqual(arc.arc.counter, 3)) goto fail;
    if (ExpectBoolEqual(tst.freed, false))    goto fail;

    FREE(f3);
    if (ExpectISizeEqual(arc.arc.counter, 2)) goto fail;
    if (ExpectBoolEqual(tst.freed, false))    goto fail;

    FREE(f);
    if (ExpectISizeEqual(arc.arc.counter, 1)) goto fail;
    if (ExpectBoolEqual(tst.freed, false))    goto fail;

    FREE(f2);
    if (ExpectISizeEqual(arc.arc.counter, 0)) goto fail;
    if (ExpectBoolEqual(tst.freed, true))     goto fail;

    return;

fail:
    PRINTI(f);
    PRINTI(f2);
}
