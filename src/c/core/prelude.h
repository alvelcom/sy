// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/time.h>
#include <sys/types.h>

typedef int8_t   i8;
typedef uint8_t  u8;
typedef int16_t  i16;
typedef uint16_t u16;
typedef int32_t  i32;
typedef uint32_t u32;
typedef int64_t  i64;
typedef uint64_t u64;
typedef float    f32;
typedef double   f64;
typedef size_t   usize;
typedef ssize_t  isize;

typedef struct __attribute__((aligned (16))) u128 {
    u64 low, high;
} u128;


#if defined(__MACH__)
#   define LONG_XSIZE(...) __VA_ARGS__
#else
#   define LONG_XSIZE(...)
#endif

#define MAX_OF(v) _Generic((v),     \
    LONG_XSIZE(isize: INT64_MAX,)   \
    LONG_XSIZE(usize: SIZE_MAX,)    \
    i8:  (u64)  INT8_MAX,           \
    u8:  (u64) UINT8_MAX,           \
    i16: (u64) INT16_MAX,           \
    u16: (u64)UINT16_MAX,           \
    i32: (u64) INT32_MAX,           \
    u32: (u64)UINT32_MAX,           \
    i64: (u64) INT64_MAX,           \
    u64: (u64)UINT64_MAX            \
)

#define MIN_OF(v) _Generic((v),     \
    LONG_XSIZE(isize: INT64_MIN,)   \
    LONG_XSIZE(usize: (i64)0,)      \
    i8:  (i64)INT8_MIN,             \
    u8:  (i64)0,                    \
    i16: (i64)INT16_MIN,            \
    u16: (i64)0,                    \
    i32: (i64)INT32_MIN,            \
    u32: (i64)0,                    \
    i64: (i64)INT64_MIN,            \
    u64: (i64)0                     \
)

#define CONVERT_INTEGER(value, targetType) ({               \
    auto _ci_value = (value);                               \
    targetType _ci_result;                                  \
    if (unlikely(                                           \
        (_ci_value > 0 && MAX_OF(_ci_result) < _ci_value)   \
        ||                                                  \
        (_ci_value < 0 && MIN_OF(_ci_result) > _ci_value)   \
    )) {                                                    \
        PANICF(                                             \
            "`%s` value %ld can't be converted to %s",      \
            S(#value), (i64)_ci_value, S(#targetType)       \
        );                                                  \
    }                                                       \
    _ci_result = (targetType)_ci_value;                     \
    _ci_result;                                             \
})

#define I8(value)    CONVERT_INTEGER(value, i8)
#define U8(value)    CONVERT_INTEGER(value, u8)
#define I16(value)   CONVERT_INTEGER(value, i16)
#define U16(value)   CONVERT_INTEGER(value, u16)
#define I32(value)   CONVERT_INTEGER(value, i32)
#define U32(value)   CONVERT_INTEGER(value, u32)
#define I64(value)   CONVERT_INTEGER(value, i64)
#define U64(value)   CONVERT_INTEGER(value, u64)
#define ISIZE(value) CONVERT_INTEGER(value, isize)
#define USIZE(value) CONVERT_INTEGER(value, usize)
#define UPTR(value)  CONVERT_INTEGER(value, uintptr_t)
#define IPTR(value)  CONVERT_INTEGER(value, intptr_t)

typedef void *Ptr;
typedef char *charPtr;
typedef char *CStr;

typedef i32 rune;
struct rune {
    u32 c;
    u32 n; // number of left bytes in UTF-8, 0 means complete rune
};

typedef struct {} Empty;
#define EMPTY (Empty *)NULL

// Str represents a valid unicode string
typedef struct {
    const char *a;
    isize len;
} Str;

typedef struct Str2 {
    Str _1, _2;
} Str2;

// ZStr is a string with 0 at the `str.a[len]`, hence `str.a` can be used
// for syscalls and other C-things.
typedef Str ZStr; 

// Bytes represent any binary data
typedef struct {
    char *a;
    isize len;
    isize cap;
} Bytes;
typedef char SliceItem_Bytes;

typedef struct {
    i32 x, y;
} Coords;

typedef struct InlineStr {
    i32  len;
    char a[];
} InlineStr;

#define ALIGN16              __attribute__ ((aligned (16)))
#define ALIGN32              __attribute__ ((aligned (32)))
#define ALIGN64              __attribute__ ((aligned (64)))
#define ALIGN128             __attribute__ ((aligned (128)))
#define ALIGN_CACHE_LINE     ALIGN64
#define always_inline        inline __attribute__ ((always_inline))
#define never_inline         __attribute__ ((noinline))

#ifndef PAGE_SIZE
#define PAGE_SIZE (4096)
#endif
static_assert(PAGE_SIZE > 1024);

#define __PASTE(a,b) a##b
#define PASTE(a,b) __PASTE(a,b)

#define __PASTE1(a) a
#define PASTE1(a) __PASTE1(a)

#define __PASTE_S(s) S(#s)
#define PASTE_S(s) __PASTE_S(s)

#define T2(t1, t2)         Tuple ## _ ## t1 ## _ ## t2
#define T3(t1, t2, t3)     Tuple ## _ ## t1 ## _ ## t2 ## _ ## t3

#define DEFINE_TUPLE2(t1, t2) \
    typedef struct { t1 _1; t2 _2; } Tuple ## _ ## t1 ## _ ## t2

#define DEFINE_TUPLE3(t1, t2, t3) \
    typedef struct { t1 _1; t2 _2; t3 _3; } Tuple ## _ ## t1 ## _ ## t2 ## _ ## t3

DEFINE_TUPLE2(isize, isize);
DEFINE_TUPLE2(i32, i32);
DEFINE_TUPLE2(i32, u32);

#define MUST_HAVE_SAME_TYPE(a, b)                           \
    static_assert(                                          \
        __builtin_types_compatible_p(typeof(a), typeof(b)), \
        #a " and " #b " must have the same type"            \
    )

#define ABS(x) ({                   \
    typeof(x) _abs_x = (x);         \
    _abs_x < 0 ? -_abs_x : _abs_x;  \
})

#undef MAX
#define MAX(a, b) ({                \
    MUST_HAVE_SAME_TYPE(a, b);      \
    typeof(a) MAX_a = (a);          \
    typeof(b) MAX_b = (b);          \
    MAX_a > MAX_b ? MAX_a : MAX_b;  \
})

#undef MIN
#define MIN(a, b) ({                \
    MUST_HAVE_SAME_TYPE(a, b);      \
    typeof(a) MIN_a = (a);          \
    typeof(b) MIN_b = (b);          \
    MIN_a < MIN_b ? MIN_a : MIN_b;  \
})

#define MAX_CAST(t, a, b) MAX((t)(a), (t)(b))
#define MIN_CAST(t, a, b) MIN((t)(a), (t)(b))

#define CLAMP(v, min, max) ({               \
    MUST_HAVE_SAME_TYPE(v, min);            \
    MUST_HAVE_SAME_TYPE(v, max);            \
    typeof(v) CLAMP_v   = (v);              \
    typeof(v) CLAMP_min = (min);            \
    typeof(v) CLAMP_max = (max);            \
    if (unlikely(CLAMP_min > CLAMP_max)) {  \
        PANICF(                             \
            "CLAMP(%lf, %lf, %lf): "        \
            "min is bigger than max",       \
            (f64)CLAMP_v,                   \
            (f64)CLAMP_min,                 \
            (f64)CLAMP_max                  \
        );                                  \
    }                                       \
    MIN(                                    \
        MAX(CLAMP_v, CLAMP_min),            \
        CLAMP_max                           \
    );                                      \
})


#define ROUNDUP(base, num) ({                       \
    static_assert(__builtin_popcount(base) == 1);   \
    ((num) + (base) - 1u) & ~((base) - 1u);         \
})

#define ROUNDDOWN(base, num) ({                     \
    static_assert(__builtin_popcount(base) == 1);   \
    ((num)) & ~((base) - 1u);                       \
})

// round up to the next power of 2, number must be > 0
#define ROUNDUP2(num) (typeof(num))(1 << (63 - __builtin_clzl(((num)<<1) - 1)))

#define CMP(a, b) ({                \
    MUST_HAVE_SAME_TYPE(a, b);      \
    typeof(a) _cmp_a = (a);         \
    typeof(a) _cmp_b = (b);         \
    _cmp_a == _cmp_b ? 0 :          \
        _cmp_a < _cmp_b ? -1 : 1;   \
})

#define DEFINE_SLICE(item, slice)   \
    typedef item SliceItem_##slice;  \
    typedef struct {                \
        item *a;                    \
        i32 len;                    \
        i32 cap;                    \
    } slice;

DEFINE_SLICE(Str,  Strs);
DEFINE_SLICE(Str2, Str2s);
DEFINE_SLICE(Strs, Strss);
DEFINE_SLICE(CStr, CStrs);
DEFINE_SLICE(ZStr, ZStrs);
DEFINE_SLICE(i32,  i32s);
DEFINE_SLICE(i64,  i64s);
DEFINE_SLICE(u32,  u32s);
DEFINE_SLICE(u64,  u64s);
DEFINE_SLICE(bool, bools);

DEFINE_SLICE(Bytes,   Bytess);
DEFINE_SLICE(charPtr, charPtrs);

#define SWAP(a, b) ({           \
    typeof(a) swap_tmp = (a);   \
    (a) = (b);                  \
    (b) = swap_tmp;             \
})

#define SPACE16 "                "

#define S(s) ((Str)      {.a = s SPACE16, .len = sizeof(s) - 1})
#define B(s) ((Bytes)    {.a = s SPACE16, .len = sizeof(s) - 1})
#define I(s) ((InlineStr){.a = s SPACE16, .len = sizeof(s) - 1})

#define ALIGNOF16(expr) \
    (16 > alignof(typeof(expr)) ? 16 : alignof(typeof(expr)))

#define GROW(c, minTarget)                                      \
    do {                                                        \
        isize grow_to = (minTarget);                            \
        if ((c).cap < grow_to) {                                \
            typeof((c).a) ptr = NULL;                           \
            isize grow_align = ALIGNOF16(*ptr);                 \
            isize grow_cap = MAX_CAST(isize,                    \
                (c).cap*2, 16/sizeof(*ptr));                    \
            if (grow_cap < grow_to) {                           \
                grow_cap = ROUNDUP(ALIGNOF16(*ptr), grow_to);   \
            }                                                   \
            isize grow_size = grow_cap * sizeof(*ptr);          \
            ptr = aligned_alloc(grow_align, grow_size);         \
            if (!ptr) { Panicf("OOM: can't grow %s", S(#c)); }  \
            if ((c).a != NULL) {                                \
                if ((c).len > 0) {                              \
                    memcpy(ptr, (c).a, (c).len * sizeof(*ptr)); \
                }                                               \
                free((c).a);                                    \
            }                                                   \
            (c).a = ptr;                                        \
            (c).cap = grow_cap;                                 \
        }                                                       \
    } while (false)


// APPEND adds one element to the slice c
#define APPEND(c, ...)                                          \
    do {                                                        \
        if (unlikely((c).len == (c).cap)) {                     \
            GROW((c), (c).len + 1);                             \
        }                                                       \
        assert((c).len < (c).cap);                              \
        (c).a[(c).len++] = (__VA_ARGS__);                       \
    } while (0)

#define REV(c, i) IDX(c, (isize)(c).len - 1 - (i))
#define LAST(c)   REV(c, 0)
#define IDX(c, i)                                               \
    ((c).a[({                                                   \
        isize IDX_i = (i);                                      \
        isize IDX_len = (c).len;                                \
        if (unlikely(IDX_i < 0)) {                              \
            PANICF("IDX(%s, %zd): negative index",              \
                S(#c), IDX_i);                                  \
        }                                                       \
        if (unlikely(IDX_i >= IDX_len)) {                       \
            PANICF(                                             \
                "IDX(%s, %zd): "                                \
                "index is too big for a slice of len %zd",      \
                S(#c), IDX_i, IDX_len                           \
            );                                                  \
        }                                                       \
        IDX_i;                                                  \
    })])

#define SUBSLICE(slice, begin, end) ((typeof(slice)){       \
    .a = &(slice).a[begin],                                 \
    .len = ({                                               \
        isize SUBS_begin = (begin);                         \
        isize SUBS_end = (end);                             \
        isize SUBS_len = (slice).len;                       \
        if (unlikely(                                       \
            SUBS_begin < 0        ||                        \
            SUBS_begin > SUBS_end ||                        \
            SUBS_end   > SUBS_len                           \
        )) {                                                \
            PANICF(                                         \
                "SUBSLICE(%s, %zd, %zd): "                  \
                "bad index (slice len = %zd)",              \
                S(#slice), SUBS_begin, SUBS_end, SUBS_len   \
            );                                              \
        }                                                   \
        (SUBS_end) - (SUBS_begin);                          \
    })                                                      \
})                                                          \

#define SHIFT(slice, newBegin) ({                           \
    auto _shift_slice = (slice);                            \
    isize _shift_begin = (newBegin);                        \
    if (unlikely(_shift_slice.len < newBegin)) {            \
        PANICF(                                             \
            "SHIFT(%s, %zd): bad index (slice len = %zd)",  \
            S(#slice), _shift_begin,  _shift_slice.len      \
        );                                                  \
    }                                                       \
    (typeof(slice)){                                        \
        _shift_slice.a   + _shift_begin,                    \
        _shift_slice.len - _shift_begin                     \
    };                                                      \
})

#define SLICE_TRUNCATE(slice, maxLen) ({                    \
    auto _st = (slice);                                     \
    SUBSLICE(_st, 0, MIN((isize)(maxLen), _st.len));        \
})

#define SLICE_UNUSED(slice) ({                              \
    typeof(slice) SU_s = (slice);                           \
    isize SU_len = ABS(SU_s.cap) - (isize)SU_s.len;         \
    if (unlikely(SU_len < 0)) {                             \
        PANICF(                                             \
            "SLICE_UNUSED(%s): no space"                    \
            " (len = %zd, cap = %zd)",                      \
            S(#slice), (isize)SU_s.len,                     \
            (isize)ABS(SU_s.cap)                            \
        );                                                  \
    }                                                       \
    SU_len                                                  \
      ? (typeof(SU_s)){ &SU_s.a[SU_s.len], SU_len }         \
      : (typeof(SU_s)){};                                   \
})

#define ARRAY_LEN(arr) (sizeof(arr) / sizeof(*(arr)))
#define SLICE_FROM_ARRAY(slice, array) ((slice){ array, ARRAY_LEN(array), 0 })
#define BYTES_FROM_ARRAY(array) ((Bytes){ (void *)(array), sizeof(array[0]) * ARRAY_LEN(array) })

#define SLICE_FROM_FAM(type, ptr, field, sizeInBytes)           \
    ((type){                                                    \
        .a = (ptr)->field,                                      \
        .len = 0,                                               \
        .cap = ((sizeInBytes) - offsetof(typeof(*(ptr)), field))\
             / sizeof(SliceItem_##type)                         \
    })

#define SLICE(type, ...) ((type){                             \
    .len = sizeof((SliceItem_##type[]){ __VA_ARGS__ }) \
         / sizeof(SliceItem_##type),                          \
    .a = (static SliceItem_##type[]){ __VA_ARGS__ },          \
})

#define CONST_SLICE(type, ...) ((type){                       \
    .len = sizeof((SliceItem_##type[]){ __VA_ARGS__ }) \
         / sizeof(SliceItem_##type),                          \
    .a = (SliceItem_##type *)((const SliceItem_##type[]){ __VA_ARGS__ }), \
})

#define APPEND_LOCAL(c, item)                               \
    (c).a[                                                  \
        ({ assert(likely((c).len < (c).cap)); (c).len++; }) \
    ] = (item)

#define LOCAL(slice, size) (slice){                         \
    .a = (SliceItem_##slice[size]){},                       \
    .len = 0,                                               \
    .cap = size                                             \
}

#define DEFINE_LOCAL_SLICE(slice, name, size)               \
    SliceItem_##slice _local##name[size];                   \
    slice name = { _local##name, 0, size };

#define MAKE_SLICE(slice, len_, cap_) ({                        \
    isize cap = MAX((isize)1, (isize)cap_);                     \
    isize len = (len_);                                         \
    SliceItem_##slice *ptr;                                     \
    constexpr usize align = alignof(typeof(*ptr)) < 16 ? 16 : alignof(typeof(*ptr)); \
    isize size = ROUNDUP(align, cap * sizeof(*ptr));            \
    ptr = aligned_alloc(align, size);                           \
    assert(ptr != NULL);                                        \
    if (len > 0) memset(ptr, 0, len * sizeof(*ptr));            \
    (slice){ ptr, len, size / sizeof(*ptr) };                   \
})

#if !defined(__MACH__)
#   define QSORT(slice, cmp, self) \
        qsort_r(slice.a, slice.len, sizeof(*slice.a), cmp, self)
#else
#   define QSORT(slice, cmp, thunk)                             \
        do {                                                    \
            struct qsortArgFlipper flipper = { cmp, thunk };    \
            qsort_r(                                            \
                slice.a, slice.len, sizeof(*slice.a),           \
                &flipper, qsortArgFlipper                       \
            );                                                  \
        } while (0)

    struct qsortArgFlipper {
        int (*cmp)(const void *a, const void *b, void *thunk);
        void *thunk;
    };
    
    static inline int qsortArgFlipper(
        void *self, const void *a, const void *b
    ) {
        struct qsortArgFlipper *flipper = self;
        return flipper->cmp(a, b, flipper->thunk);
    }
#endif

#define NOT_IMPLEMENTED() PANICF("Not implemented")

#define TODO(cond)                                          \
    if (cond) {                                             \
        PANICF(#cond " is not implemented");                \
    }

#define PANICF(fmt, ...) Panicf(                            \
    "sysh: %s:%d: %s: " fmt,                                \
    S(__FILE__), __LINE__, PRETTY_FUNCTION                  \
    , ##__VA_ARGS__)

#define MUST(cond, val) ({                                  \
    typeof(val) _ = (val);                                  \
    if (!likely(cond)) {                                    \
        PANICF(                                             \
            "%s has invalid value %ld and %s has failed",   \
            #val, (isize)_, #cond);                         \
    }                                                       \
    _;                                                      \
})

#define assert(cond)                                        \
    if (unlikely(!(cond))) {                                \
        PANICF("assert(" #cond ") has failed");             \
    } else {}

#define NEW(val)                                            \
    ((typeof(val) *)(                                       \
        alignof(typeof(val)) >= 8                           \
        ? aligned_alloc(alignof(typeof(val)), sizeof(val))  \
        : malloc(sizeof(val))                               \
    ))


// Panicf is defined in fmt.c
void Panicf(const char *restrict fmt, ...) __attribute__((cold, noreturn));

typedef i64 monotonic;
typedef i64 duration; // time spent in nanoseconds

#define NOW_USING(clk) ({                               \
    struct timespec tp;                                 \
    clock_gettime(clk, &tp);                            \
    (duration)tp.tv_sec*Second + (duration)tp.tv_nsec;  \
})

#define NOW() NOW_USING(CLOCK_MONOTONIC)

#if defined(CLOCK_MONOTONIC_COARSE)
#   define NOW_COARSE() NOW_USING(CLOCK_MONOTONIC_COARSE)
#elif defined(CLOCK_MONOTONIC_RAW)
#   define NOW_COARSE() NOW_USING(CLOCK_MONOTONIC_RAW)
#else
#   define NOW_COARSE() NOW_USING(CLOCK_MONOTONIC)
#endif

#define SINCE(time)        ((duration)(NOW() - (time)))
#define SINCE_COARSE(time) ((duration)(NOW_COARSE() - (time)))

#define Nanosecond  ((duration)1)
#define Microsecond ((duration)1e3)
#define Millisecond ((duration)1e6)
#define Second      ((duration)1e9)
#define Minute      (60 * Second)
#define Hour        (60 * Minute)

static inline duration timevalToDuration(struct timeval tv) {
    return tv.tv_sec*Second + tv.tv_usec*Microsecond;
}

static inline i32 NanoSleep(duration t) {
    return nanosleep(&(struct timespec){
        .tv_sec  = t/Second,
        .tv_nsec = t%Second
    }, NULL);
}

typedef enum : u8 {
    NotSet = 0b00,
    //       0b01 is a forbidden state
    False  = 0b10,
    True   = 0b11,
} Tri;

static inline Tri TriJoin(Tri a, Tri b) { return b & 0b10 ? b : a; }
static inline Tri TriNot(Tri a)         { return a ^ (a >> 1); }
static inline Tri TriAnd(Tri a, Tri b)  { return a & b; }
static inline Tri TriOr(Tri a, Tri b)   { return ((a|b)&0b01) | (a&b&0b10); }

#define atomic _Atomic

#define Atomic(op, memorder, ...) \
    __atomic_##op(__VA_ARGS__, __ATOMIC_##memorder)

#define Fence(memorder) \
    __atomic_thread_fence(__ATOMIC_##memorder)

#define __ATOMIC_TODO    __ATOMIC_SEQ_CST
#define __ATOMIC_Acquire __ATOMIC_ACQUIRE
#define __ATOMIC_Release __ATOMIC_RELEASE
#define __ATOMIC_Relaxed __ATOMIC_RELAXED
#define __ATOMIC_SeqCst  __ATOMIC_SEQ_CST

#if defined(__x86_64__)
#   include <immintrin.h>
#   define AtomicYield() _mm_pause()
#else
#   define AtomicYield() do {} while(0)
#endif

#define likely(x)   __builtin_expect_with_probability(!!(x), 1, 0.9)
#define unlikely(x) __builtin_expect_with_probability(!!(x), 1, 0.1)
#define assume(cond) __attribute__((assume (cond)))
#define COLD         __attribute__((cold))
#define NORETURN     __attribute__((noreturn))
#define PURE         __attribute__((pure))
#define MAYBE_UNUSED __attribute__((unused))

#if defined(__clang__) || __GNUC__ >= 15
#   define MUST_TAIL    __attribute__((musttail))
#else
#   define MUST_TAIL
#endif

typedef struct {
    Str func;
    Str file;
    i32 line;
} CodeLocation;

#define PRETTY_FUNCTION ((Str){ .a = __PRETTY_FUNCTION__, .len = sizeof(__PRETTY_FUNCTION__) - 1 })

#define CODE_LOCATION                       \
    ({                                      \
        static const CodeLocation cl = {    \
            .func = PRETTY_FUNCTION,        \
            .file = S(PKG "/" __FILE__),    \
            .line = __LINE__,               \
        };                                  \
        &cl;                                \
    })

