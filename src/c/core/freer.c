// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/freer.h"

#include <stdalign.h>
#include <stdarg.h>
#include <stdlib.h>

#include "core/reflection.h"

/*
 * Malloc-based freers
 */

TYPE_INFO_FIELDS(Freer2)
    {S("0"), sizeof(Freer), 0,               &FreerTI},
    {S("1"), sizeof(Freer), sizeof(Freer),   &FreerTI},
END_TYPE_INFO_FIELDS

TYPE_INFO_FIELDS(Freer3)
    {S("0"), sizeof(Freer), 0,               &FreerTI},
    {S("1"), sizeof(Freer), sizeof(Freer),   &FreerTI},
    {S("2"), sizeof(Freer), 2*sizeof(Freer), &FreerTI},
END_TYPE_INFO_FIELDS

static void mallocFree1(void *self) {
    Freer *f = self;
    FREE(f[0]);
    free(f);
}

static void mallocFree2(void *self) {
    Freer *f = self;
    FREE(f[0]);
    FREE(f[1]);
    free(f);
}

static void mallocFree3(void *self) {
    Freer *f = self;
    FREE(f[0]);
    FREE(f[1]);
    FREE(f[2]);
    free(f);
}

IMPLEMENT_CUSTOM(Freer, MallocFreer, void)
    .selfTI = &PtrTI,
    .Free = free,
END_IMPLEMENT

IMPLEMENT_CUSTOM(Freer, MallocFreer1, Freer1)
    .selfTI = &FreerTI,
    .Free = mallocFree1,
END_IMPLEMENT

IMPLEMENT_CUSTOM(Freer, MallocFreer2, Freer2)
    .selfTI = &Freer2TI,
    .Free = mallocFree2,
END_IMPLEMENT

IMPLEMENT_CUSTOM(Freer, MallocFreer3, Freer3)
    .selfTI = &Freer3TI,
    .Free = mallocFree3,
END_IMPLEMENT

/*
 * Atomic Reference Counter
 */

TYPE_INFO_FIELDS(ARC)
    TIFIELD(ARC, counter,  &u32TI),
    TIFIELD(ARC, malloced, &boolTI),
    {S("freers"), sizeof(Freer), offsetof(ARC, freers), &FreerTI,
        .array=true, .arraySizeU16=offsetof(ARC, freersLen)},
END_TYPE_INFO_FIELDS

ARC *NewARC(Freer f) {
    ARC1 *p = aligned_alloc(alignof(ARC1), sizeof(ARC1));
    *p = MkARC(true, 1, f);
    return &p->arc;
}

void arcDoFree(ARC *arc) {
    ARC cp = *arc;
    //Fence(Acquire);
    for (u16 i = 0; i < cp.freersLen; i++) {
        FREE(arc->freers[i]);
    }
    if (cp.malloced) {
        free(arc);
    }
}

static void arcFree(void *self) { ARCFree(self); }

IMPLEMENT(Freer, ARC)
    .Free = arcFree,
END_IMPLEMENT
