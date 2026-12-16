// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/interface.h"

#define NoFreer ((Freer){})

typedef Freer Freer2[2];
typedef Freer Freer3[3];

extern const TypeInfo Freer2TI;
extern const TypeInfo Freer3TI;

IMPLEMENT_PROTO(Freer, MallocFreer,  void);
IMPLEMENT_PROTO(Freer, MallocFreer1, Freer);
IMPLEMENT_PROTO(Freer, MallocFreer2, Freer);
IMPLEMENT_PROTO(Freer, MallocFreer3, Freer);

typedef struct ARC {
    volatile u32 counter;
    bool  malloced;
    u16   freersLen;
    Freer freers[];
} ARC;

typedef struct { ARC arc;                   } ARC0;
typedef struct { ARC arc; Freer f0;         } ARC1;
typedef struct { ARC arc; Freer f0, f1;     } ARC2;
typedef struct { ARC arc; Freer f0, f1, f2; } ARC3;

typedef ARC *ARCPtr;

ARC *NewARC(Freer f);
#define MkARC(malloced, numFreers, ...) \
    ((ARC ## numFreers){{1, malloced, numFreers}, ##__VA_ARGS__})

extern const TypeInfo ARCTI;
IMPLEMENT_PROTO(Freer, ARCFreer, ARC);

static inline ARC *ARCClone(ARC *arc) {
    if (!arc) {
        return arc;
    }
    Atomic(add_fetch, Release, &arc->counter, 1);
    return arc;
}

// ARCFree returns true, when it was the last reference and cleaning have taken
// place
static inline bool ARCFree(ARC *arc) {
    if (!arc) {
        return false;
    }
    if (Atomic(sub_fetch, Release, &arc->counter, 1) == 0) {
        void arcDoFree(ARC *arc);
        arcDoFree(arc);
        return true;
    }
    return false;
}
