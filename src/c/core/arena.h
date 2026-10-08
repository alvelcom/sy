// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include <stdalign.h>
#include <stddef.h>
#include <sys/types.h>
#include <strings.h>

#include "core/interface.h"

typedef struct Arena {
    // all private
    u32    sizes[4] ALIGN16;
    void  *bases[4];
    struct arenaFreers *nextFreers;
    struct arenaPtrs   *nextPtrs;
} Arena;

static_assert(sizeof(Arena) == 64, "a single cache line");

void ArenaAddSpan(Arena *a, void *span, u32 size);
Arena *NewArena();
Arena *ArenaFromFreer(Freer f);

void  FreeArena(Arena *a);
IMPLEMENT_PROTO(Freer, ArenaFreer, Arena);

__attribute__ ((malloc))
void *ArenaAlloc(Arena *a, isize align, isize size);

void *ArenaRealloc(Arena *a, void *ptr, isize oldSize, isize newSize, isize align);
void *ArenaCopy(Arena *a, void *src, isize size, isize align);

void ArenaOnFree(Arena *a, Freer f);

isize ArenaGetInstantFree(Arena *a);

#define ARENA_ALLOC(a, typ) ({                                          \
    typ *__tmp = (typ *)ArenaAlloc((a), alignof(typ), sizeof(typ));     \
    if (__tmp) bzero(__tmp, sizeof(typ));                               \
    __tmp;                                                              \
})
#define ARENA_ALLOC_N(a, typ, n) ({                                     \
    isize __size = (n) * sizeof(typ);                                   \
    typ *__tmp = (typ *)ArenaAlloc((a), alignof(typ), __size);          \
    if (__tmp) { bzero(__tmp, __size); }                                \
    __tmp;                                                              \
})

#define ARENA_MAKE_SLICE(arena, slice, len_, cap_) ({                   \
    isize _a_cap = (cap_);                                              \
    isize _a_len = (len_);                                              \
    typeof(*((slice *)0)->a) _a_typ;                                    \
    constexpr usize _a_align = 16 > alignof(typeof(_a_typ)) ? 16 : alignof(typeof(_a_typ)); \
    isize _a_size = ROUNDUP(_a_align, _a_cap * sizeof(_a_typ));         \
    _a_cap = _a_size / sizeof(_a_typ);                                  \
    void *_a_ptr = ArenaAlloc((arena), _a_align, _a_size);              \
    memset(_a_ptr, 0, _a_len * sizeof(_a_typ));                         \
    (slice){ _a_ptr, _a_len, _a_cap };                                  \
})

#define ARENA_COPY_SLICE(arena, typ, src) ((typ){                       \
    .a = ARENA_COPY_N(arena, (src).a, (src).len),                       \
    .len = (src).len,                                                   \
    .cap = (src).len,                                                   \
})

#define ARENA_NEW(a, typ, var) \
    typ *var = ArenaAlloc((a), alignof(typ), sizeof(typ)); \
    *var = (typ)

#define ARENA_COPY_N(a, src, n) \
    ArenaCopy(a, src, n*sizeof(src[0]), alignof(typeof(src[0]))) 

#define APPEND_ARENA(arena, slice, ...)                                 \
    do {                                                                \
        if (unlikely((slice).len == (slice).cap)) {                     \
            isize oldSize = (slice).cap * sizeof((slice).a[0]);         \
            isize growBy = oldSize < 128   ? 4 : 2;                     \
            (slice).cap = (slice).cap == 0 ? 4 : (slice).cap * growBy;  \
            isize newSize = (slice).cap * sizeof((slice).a[0]);         \
            isize align   = MAX((usize)16, alignof(typeof((slice).a[0])));      \
            (slice).a = ArenaRealloc(                                   \
                (arena), (slice).a, oldSize, newSize, align             \
            );                                                          \
        }                                                               \
        (slice).a[(slice).len++] = (__VA_ARGS__);                       \
    } while (0)

