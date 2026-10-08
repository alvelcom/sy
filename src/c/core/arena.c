// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <string.h>

#include "arena.h"

#if __has_feature(address_sanitizer)
#   include <sanitizer/asan_interface.h>
#else
#   define ASAN_POISON_MEMORY_REGION(ptr, size)
#   define ASAN_UNPOISON_MEMORY_REGION(ptr, size)
#endif

#include "core/str.h"
#include "core/simd.h"
#include "core/reflection.h"

constexpr i32 ARENA_PTRS   = 8 - 1;
constexpr i32 ARENA_FREERS = 3;

struct arenaPtrs {
    void *ptrs[ARENA_PTRS];
    struct arenaPtrs *next;
};

struct arenaFreers {
    Freer freers[ARENA_FREERS];
    struct arenaFreers *next;
};

#if __has_feature(address_sanitizer)
    constexpr isize asan = 1;
#else
    constexpr isize asan = 0;
#endif

TYPE_INFO_OPAQUE_PTR(Arena);

void ArenaAddSpan(Arena *a, void *span, u32 size) {
    i32 smallest = 0;
    for (i32 i = 1; i < 4; i++) {
        if (a->sizes[i] < a->sizes[smallest]) {
            smallest = i;
        }
    }

    if (a->sizes[smallest] >= size) {
        return;
    }

    a->bases[smallest] = span;
    a->sizes[smallest] = size;

    for (i32 i = 1; i < 4; i++) {
        if (a->sizes[i - 1] > a->sizes[i]) {
            SWAP(a->sizes[i - 1], a->sizes[i]);
            SWAP(a->bases[i - 1], a->bases[i]);
        }
    }
}

static void addFreeListPtr(Arena *a, void *ptr) {
    if (a->nextPtrs) {
        for (i8 i = 0; i < ARENA_PTRS; i++) if (!a->nextPtrs->ptrs[i]) {
            a->nextPtrs->ptrs[i] = ptr;
            return;
        }
    }

    ARENA_NEW(a, struct arenaPtrs, ptrs) {
        .ptrs = {},
        .ptrs[0] = ptr,
        .next = a->nextPtrs,
    };
    a->nextPtrs = ptrs;
}

static void *allocNew(Arena *a, isize align, isize size) {
    if (size >= PAGE_SIZE - sizeof(struct arenaPtrs)) {
        void *ptr = aligned_alloc(align, size);
        if (ptr) {
            addFreeListPtr(a, ptr);
        }
        return ptr;
    }

    void *span = aligned_alloc(PAGE_SIZE, PAGE_SIZE);
    if (!span) {
        Panicf("out of memory");
    }
    ASAN_POISON_MEMORY_REGION(span, PAGE_SIZE);
    ArenaAddSpan(a, span, PAGE_SIZE);
    addFreeListPtr(a, span);
    return ArenaAlloc(a, align, size);
}

static void *allocAligned(Arena *a, isize align, isize size) {
    // align must be a power of 2
    assert(align < UINT32_MAX && __builtin_popcount((u32)align) == 1);

    // size must be a multiple of align
    assert((size & (align - 1)) == 0);

    for (i32 i = 0; i < 4; i++) {
        if (!a->sizes[i]) {
            continue;
        }
        
        uintptr_t ptr = (uintptr_t)a->bases[i];
        uintptr_t aligned = (ptr + align - 1) & ~(align - 1);
        uintptr_t total = aligned - ptr + size + 2*align*asan;
        if (total <= a->sizes[i]) {
            a->sizes[i] -= (u32)total;
            a->bases[i] += total;
            void *out = (void *)aligned + align*asan;
            ASAN_UNPOISON_MEMORY_REGION(out, size);
            return out;
        }
    }

    return allocNew(a, align, size);
}

Arena *NewArena() {
    Arena a = {};
    ARENA_NEW(&a, Arena, out) a;
    return out;
}

Arena *ArenaFromFreer(Freer f) {
    Arena *a = CAST(f, ArenaFreer);
    if (!a) {
        a = NewArena();
        ArenaOnFree(a, f);
    }
    return a;
}

void FreeArena(Arena *a) {
    if (!a) {
        return;
    }

    for (struct arenaFreers *ptr = a->nextFreers; ptr != 0; ) {
        struct arenaFreers *next = ptr->next;
        for (i8 i = ARENA_FREERS - 1; i >= 0; i--) {
            FREE(ptr->freers[i]);
        }
        ptr = next;
    }
    for (struct arenaPtrs *ptr = a->nextPtrs; ptr != 0; ) {
        struct arenaPtrs *next = ptr->next;
        for (i8 i = ARENA_PTRS - 1; i >= 0; i--) {
            free(ptr->ptrs[i]);
        }
        ptr = next;
    }
}

static void freeArena(void *a) { FreeArena(a); }

IMPLEMENT(Freer, Arena) 
    .Free = freeArena
END_IMPLEMENT

void *ArenaAlloc(Arena *a, isize align, isize size) {
    assert(a);

    // printf(
    //     "arena: %4d %4d %4d %4d %p\n",
    //     a->sizes[0], a->sizes[1], a->sizes[2], a->sizes[3], a
    // );


    if (unlikely(align > 0x10)) {
        return allocAligned(a, align, size);
    }
    
    align = 0x10;
    size  = (size + 0xF) & ~0xF;
    if (asan) {
        size += align * 2;
    }
    if (size == 0) {
        size = align;
    }

    u32x4 sizes   = u32x4Load(&a->sizes);
    u32x4 request = u32x4Init((u32)size - 1);
    // e.g. {32, 64, 0, 512} > 63 => 0000111100001111
    u32 mask = u8x16Mask(u32x4Cast_u8x16(u32x4Greater(sizes, request)));
    if (unlikely(!mask)) {
        return allocNew(a, align, size - 2*align*asan);
    }

    // 0101 => count trailing zeroes => 0
    u32 index = __builtin_ctz(mask) >> 2;
    a->sizes[index] -= (u32)size;
    void *out = a->bases[index] + a->sizes[index];

    if (asan) {
        out += align;
        ASAN_UNPOISON_MEMORY_REGION(out, size - 2*align);
    }

    return out;
}

void *ArenaRealloc(Arena *a, void *ptr, isize oldSize, isize newSize, isize align) {
    void *out = ArenaAlloc(a, align, newSize);
    if (oldSize) {
        assert(ptr);
        memcpy(out, ptr, oldSize);
        if (!a) {
            free(ptr);
        } else {
            ASAN_POISON_MEMORY_REGION(ptr, oldSize);
            ArenaAddSpan(a, ptr, (u32)oldSize);
        }
    }
    return out;
}

void *ArenaCopy(Arena *a, void *src, ssize_t size, ssize_t align) {
    if (size == 0) {
        return NULL;
    }
    void *space = ArenaAlloc(a, align, size);
    memcpy(space, src, size);
    return space;
}

void ArenaOnFree(Arena *a, Freer f) {
    if (a->nextFreers) {
        for (i8 i = 0; i < ARENA_FREERS; i++) {
            if (!a->nextFreers->freers[i].tab) {
                a->nextFreers->freers[i] = f;
                return;
            }
        }
    }

    ARENA_NEW(a, struct arenaFreers, ptr) {
        .freers = {},
        .freers[0] = f,
        .next = a->nextFreers,
    };
    a->nextFreers = ptr;
}

isize ArenaGetInstantFree(Arena *a) {
    u32 biggest = 0;
    for (i32 i = 0; i < 4; i++) {
        biggest = MAX(biggest, a->sizes[i]);
    }
    return biggest;
}

