// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <errno.h>
#include <sys/param.h>
#include <unistd.h>

#include "core/defer.h"
#include "core/error.h"
#include "core/fs.h"
#include "core/str.h"

#if defined(__MACH__)
#   include <mach-o/dyld.h>

    static bool getSelf(char *buf, isize size) {
        u32 len = size;
        return 0 != _NSGetExecutablePath(buf, &len);
    }
#elif defined(__linux__)

    static bool getSelf(char *buf, isize size) {
        isize len = readlink("/proc/self/exe", buf, size);
        if (len > 0) {
            assert(len < size);
            buf[len] = '\0';
        }
        return len < 0;
    }
#elif defined(__FreeBSD__)
#   include <sys/sysctl.h>
#   include <sys/types.h>

    static isize getSelf(char *buf, isize size) {
        int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PATHNAME, -1 };
        usize len = size;
        return sysctl(mib, 4, buf, &len, NULL, 0) != 0;
    }
#else
#   error "unsupported platform"
#endif

ZStr BinaryFolder(Arena *a) {
    char buf[PATH_MAX];
    errno = 0;
    if (getSelf(buf, sizeof(buf))) {
        Panicf("can't get executable path: %w", LastErrNo());
    }

    char resolved[PATH_MAX];
    if (realpath(buf, resolved) == NULL) {
        Panicf("can't resolve executable path: %w", LastErrNo());
    }
    return PathJoin(a, InplaceStr(resolved), S(".."));
}


// PathJoin takes a canonical absolute path and appends a relative or absolute
// path with potential .. or . inside
ZStr PathJoin(Arena *a, Str abs, Str rel) {
    Arena tmp = {};
    char buf[512];
    ArenaAddSpan(&tmp, buf, sizeof(buf));
    defer { FreeArena(&tmp); }

    // check, if rel is in fact absolute, and if it is, we don't need the abs
    Strs left = {};
    Strs right = StrSplitByte(&tmp, rel, '/');
    if (!StrHasPrefix(rel, S("/"))) {
        left = StrSplitByte(&tmp, abs, '/');
        if (left.len == 2 && left.a[1].len == 0) {
            left.len = 1;
        }
    } else {
        APPEND_ARENA(&tmp, left, (Str){});
    }

    for (i32 i = 0; i < right.len; i++) {
        Str s = right.a[i];
        if (StrEqual(s, S(".."))) {
            if (left.len > 1) {
                left.len--;
            }
        } else if (StrEqual(s, S("."))) {
            // nop
        } else if (StrEqual(s, S(""))) {
            // nop
        } else {
            APPEND_ARENA(&tmp, left, s);
        }
    }
    if (left.len <= 1) {
        return StrCopyNull(a, S("/"));
    }

    APPEND_ARENA(&tmp, left, S(""));
    ZStr out = StrJoin(a, left, S("/"));

    // replace last '/' with NUL
    out.len--;
    char *str = (char *)out.a;
    str[out.len] = '\0';

    return out;
}

Str PathBasename(Str path, Str suffix) {
    if (path.len == 0) {
        return path;
    }
    isize slash = StrLastIndexByte(path, '/');
    if (slash >= 0) {
        path = SHIFT(path, slash + 1);
    }
    if (StrHasSuffix(path, suffix)) {
        path = SUBSLICE(path, 0, path.len - suffix.len);
    }
    return path;
}
