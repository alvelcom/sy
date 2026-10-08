// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/str.h"

#include <string.h>

#include "core/reflection.h"
#include "core/fmt.h"
#include "testing/testing.h"

void TestStrsWithPrefix() {
    Strs s = SLICE(
        Strs,
        S("aa"),    // 0
        S("aaaa"),  // 1
        S("aaab"),  // 2
        S("aaac"),  // 3
        S("aad"),   // 4
        S("aae"),   // 5
        S("ab"),    // 6
        S("dab")    // 7
    );

    struct {
        char *prefix, *first, *last;
    } *cur, cases[] = {
        {"",    "aa",   "dab"},
        {"a",   "aa",   "ab"},
        {"aa",  "aa",   "aae"},
        {"aaa", "aaaa", "aaac"},
        {"ab",  "ab",   "ab"},
        {"aaf", NULL},
        {"ac",  NULL},
        {},
    };

    for (cur = cases; cur->prefix != NULL; cur++) {
        Printf("prefix = %+zq", cur->prefix);
        Strs out = StrsWithPrefix(s, InplaceStr(cur->prefix));
        Printf(" -> %d %v\n", out.len, MkIface(StrsTI, &out));
        if (cur->first == NULL) {
            ExpectISizeEqual(out.len, 0);
            continue;
        }
        if (out.len == 0) {
            Printf("this prefix is expected to have some items\n");
            current->failed = true;
            continue;
        }

        ExpectStrEqual(IDX(out, 0), InplaceStr(cur->first));
        ExpectStrEqual(LAST(out), InplaceStr(cur->last));
    }
}

void TestStrsWithPrefix_empty() {
    Strs out = StrsWithPrefix((Strs){}, S(""));
    ExpectISizeEqual(out.len, 0);

    out = StrsWithPrefix((Strs){}, S("xxx"));
    ExpectISizeEqual(out.len, 0);
}

void TestStrIndexByte() {

    void f(isize expected, Str s, u8 needle, i32 prefix) {
        Str haystack = SHIFT(s, prefix);
        isize idx = StrIndexByte(haystack, needle);
        if (ExpectISizeEqual(idx, expected)) {
            Printf("\toriginal = %q, len = %d\n", s, s.len);
            Printf("\thaystack = %q, len = %d\n", haystack, haystack.len);
            Printf("\tprefix = %d\n", prefix);
        }
    }
    void b(isize expected, Str s, u8 needle, i32 prefix) {
        Str haystack = SUBSLICE(s, 0, s.len - prefix);
        isize idx = StrIndexByte(haystack, needle);
        if (ExpectISizeEqual(idx, expected)) {
            Printf("\toriginal = %q, len = %d\n", s, s.len);
            Printf("\thaystack = %q, len = %d\n", haystack, haystack.len);
            Printf("\tprefix = %d\n", prefix);
        }
    }

#define T16(result, haystack, needle) \
        ExpectISizeEqual(StrIndexByte(S(haystack), needle), result); \
        f(result, S("_" haystack), needle, 1); \
        f(result, S("__" haystack), needle, 2); \
        f(result, S("_ _" haystack), needle, 3); \
        f(result, S("_  _" haystack), needle, 4); \
        f(result, S("_   _" haystack), needle, 5); \
        f(result, S("_    _" haystack), needle, 6); \
        f(result, S("_     _" haystack), needle, 7); \
        f(result, S("_      _" haystack), needle, 8); \
        f(result, S("_       _" haystack), needle, 9); \
        f(result, S("_        _" haystack), needle, 10); \
        f(result, S("_         _" haystack), needle, 11); \
        f(result, S("_          _" haystack), needle, 12); \
        f(result, S("_           _" haystack), needle, 13); \
        f(result, S("_            _" haystack), needle, 14); \
        f(result, S("_             _" haystack), needle, 15); \
        f(result, S("_              _" haystack), needle, 16); \
        b(result, S(haystack "_"), needle, 1); \
        b(result, S(haystack "__"), needle, 2); \
        b(result, S(haystack "_ _"), needle, 3); \
        b(result, S(haystack "_  _"), needle, 4); \
        b(result, S(haystack "_   _"), needle, 5); \
        b(result, S(haystack "_    _"), needle, 6); \
        b(result, S(haystack "_     _"), needle, 7); \
        b(result, S(haystack "_      _"), needle, 8); \
        b(result, S(haystack "_       _"), needle, 9); \
        b(result, S(haystack "_        _"), needle, 10); \
        b(result, S(haystack "_         _"), needle, 11); \
        b(result, S(haystack "_          _"), needle, 12); \
        b(result, S(haystack "_           _"), needle, 13); \
        b(result, S(haystack "_            _"), needle, 14); \
        b(result, S(haystack "_             _"), needle, 15); \
        b(result, S(haystack "_              _"), needle, 16); \

    T16(-1, "", '_');
    T16(0, "_", '_');
    T16(0, "_a", '_');
    T16(0, "_aa", '_');
    T16(0, "_aaa", '_');
    T16(0, "_aaaa", '_');
    T16(0, "_aaaaa", '_');
    T16(0, "_aaaaaa", '_');
    T16(0, "_aaaaaaa", '_');
    T16(0, "_aaaaaaaa", '_');
    T16(0, "_aaaaaaaaa", '_');
    T16(0, "_aaaaaaaaaa", '_');
    T16(0, "_aaaaaaaaaaa", '_');
    T16(0, "_aaaaaaaaaaaa", '_');
    T16(0, "_aaaaaaaaaaaaa", '_');
    T16(0, "_aaaaaaaaaaaaaa", '_');
    T16(0, "_aaaaaaaaaaaaaaa", '_');
    T16(0, "_aaaaaaaaaaaaaaaa", '_');
    T16(0, "_aaaaaaaaaaaaaaaaa", '_');
    T16(1, "a_", '_');
    T16(2, "aa_", '_');
    T16(3, "aaa_", '_');
    T16(4, "aaaa_", '_');
    T16(5, "aaaaa_", '_');
    T16(6, "aaaaaa_", '_');
    T16(7, "aaaaaaa_", '_');
    T16(8, "aaaaaaaa_", '_');
    T16(9, "aaaaaaaaa_", '_');
    T16(10, "aaaaaaaaaa_", '_');
    T16(11, "aaaaaaaaaaa_", '_');
    T16(12, "aaaaaaaaaaaa_", '_');
    T16(13, "aaaaaaaaaaaaa_", '_');
    T16(14, "aaaaaaaaaaaaaa_", '_');
    T16(15, "aaaaaaaaaaaaaaa_", '_');
    T16(16, "aaaaaaaaaaaaaaaa_", '_');
    T16(17, "aaaaaaaaaaaaaaaaa_", '_');
    T16(-1, "sadfsdf", '_');
    T16(1,  "s_f", '_');
    T16(2,  "ss_f", '_');
    T16(3,  "sdf_f", '_');
    T16(4,  "sdfs_", '_');
    T16(4,  "sdfs_df", '_');
    T16(20, "XXXXXXXXXXXXXXXXsdfs_df", '_');
    T16(4,  "XXXX_XXXXXXXXXXXsdfs_df", '_');
    T16(0,  "___________________", '_');
    T16(-1, "0123456789abcdef0123456789abcdef0123456789abcdef", '_');
    T16(0x20, "0123456789abcdef0123456789abcdef_123456789abcdef", '_');
    T16(0x21, "0123456789abcdef0123456789abcdef0_23456789abcdef", '_');
    T16(0x22, "0123456789abcdef0123456789abcdef01_3456789abcdef", '_');
    T16(0x23, "0123456789abcdef0123456789abcdef012_456789abcdef", '_');
    T16(0x24, "0123456789abcdef0123456789abcdef0123_56789abcdef", '_');
    T16(0x25, "0123456789abcdef0123456789abcdef01234_678_a_cdef", '_');
    T16(0x26, "0123456789abcdef0123456789abcdef012345_7_9abcdef", '_');
    T16(0x27, "0123456789abcdef0123456789abcdef0123456_89_bcdef", '_');
    T16(0x28, "0123456789abcdef0123456789abcdef01234567_9abcdef", '_');
    T16(0x29, "0123456789abcdef0123456789abcdef012345678_abcdef", '_');
    T16(0x2a, "0123456789abcdef0123456789abcdef0123456789_bcdef", '_');
    T16(0x2b, "0123456789abcdef0123456789abcdef0123456789a_cdef", '_');
    T16(0x2c, "0123456789abcdef0123456789abcdef0123456789ab_def", '_');
    T16(0x2d, "0123456789abcdef0123456789abcdef0123456789abc_ef", '_');
    T16(0x2e, "0123456789abcdef0123456789abcdef0123456789abcd_f", '_');
    T16(0x2f, "0123456789abcdef0123456789abcdef0123456789abcde_", '_');
#   undef T

    Str s = SUBSLICE(S("0123456789ab_def"), 0, 7);
    ExpectISizeEqual(StrIndexByte(s, '_'), -1);
}

void TestStrLastIndexByte() {
#   define T(result, haystack, needle) ExpectISizeEqual(StrLastIndexByte(S(haystack), needle), result)
    T(-1, "", '_');
    T(-1, "sdfsdf", '_');
    T(4,  "sdfs_df", '_');
    T(20, "XXXXXXXXXXXXXXXXsdfs_df", '_');
    T(20, "XXXX_XXXXXXXXXXXsdfs_df", '_');
    T(18, "___________________", '_');
    T(0x10, "0123456789abcdef_123456789abcdef0123456789abcdef", '_');
    T(0x20, "0123456789abcdef_123456789abcdef_123456789abcdef", '_');
    T(0x21, "0123456789abcdef_123456789abcdef__23456789abcdef", '_');
    T(0x22, "0123456789abcdef_123456_89abcdef___3456789abcdef", '_');
    T(0x23, "0123_56789abcdef_123456789abcdef____456789abcdef", '_');
    T(0x24, "0123456789a_cdef_123456789abcdef_____56789abcdef", '_');
    T(0x25, "0123456789abcdef_123456789abcdef______6789abcdef", '_');
    T(0x26, "0123456789abcdef_12345_789abcdef_______789abcdef", '_');
    T(0x27, "0123456789abcdef_123456789abcdef________89abcdef", '_');
    T(0x28, "0123456789abcdef_123456_89abcdef_________9abcdef", '_');
    T(0x29, "0123456789abcdef_123456789abcdef__________abcdef", '_');
    T(0x2a, "0123456789abcdef_123456789abcdef___________bcdef", '_');
    T(0x2b, "01234_6789abcdef_123456789abcdef____________cdef", '_');
    T(0x2c, "0123456789abcdef_123456789abcdef_____________def", '_');
    T(0x2d, "0123456789abcdef_123456789abcdef______________ef", '_');
    T(0x2e, "0123456789abcdef_123456789abcdef_______________f", '_');
    T(0x2f, "0123456789abcdef_123456789abcdef________________", '_');
#   undef T
}
