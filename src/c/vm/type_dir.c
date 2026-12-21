// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <errno.h>
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/param.h>
#include <sys/stat.h>
#include <unistd.h>

#include "core/arena.h"
#include "core/bytes.h"
#include "core/fs.h"
#include "core/str.h"

#include "vm/alloc.h"
#include "vm/value.h"

#define XSTR_STAR  ((char)0x11)
#define XSTR_TILDE ((char)0x12)

/*
 * Directory support
 */

static Value mkDir(Zone *z, Str path) {
    assert(path.len < INT32_MAX);

    // extra 1 to have a null terminated string
    u32 size = ((u32)ValueSize-1 + (u32)path.len+1) / ValueSize;
    Stored *s = ZAlloc(z, VDir, 1 + size);
    memcpy(&s->a[0], path.a, path.len);

    Value v = (Value){.ref = {
        .hdr = VTSPlainHdr(VDir),
        .data = path.len,
        .ptr = s,
    }};

    return v;
}

ZStr VDirRef(Value v) {
    assert(VType(v) == VDir);
    Stored *s = v.ref.ptr;
    return (ZStr){ (void *)&s->a[0], v.ref.data };
}

Value MkCWD(Zone *z) {
    char buf[PATH_MAX];
    char *name = getcwd(buf, sizeof(buf));
    if (!name) {
        return PackIface(Errorf(
            "dir", "can't get current directory name: %w", LastErrNo()
        ));
    }
    i32 len = strlen(name);

    if (access(name, X_OK)) {
        return PackIface(Errorf(
            "dir", "can't open the current directory: %w", LastErrNo()
        ));
    }
    int fd = open(name, O_CLOEXEC | O_DIRECTORY | O_RDONLY);
    if (fd < 0) {
        return PackIface(Errorf(
            "dir", "can't open the current directory: %w", LastErrNo()
        ));
    }
    close(fd);

    return mkDir(z, (Str){name, len});
}

Value MkRootDir(Zone *z) {
    return mkDir(z, S("/"));
}

Value VChangeDir(Zone *z, CONSUME Value cwd, Str path) {
    Arena a = {};
    char buf[512];
    ArenaAddSpan(&a, buf, sizeof(buf));
    defer {
        VRelease(cwd);
        FreeArena(&a);
    }

    Str new = PathJoin(&a, VDirRef(cwd), path);
    if (access(new.a, X_OK)) {
        return PackIface(Errorf(
            "dir", "can't change directory: %w", LastErrNo()
        ));
    }

    int fd = open(new.a, O_CLOEXEC | O_RDONLY | O_DIRECTORY);
    if (fd < 0) {
        return PackIface(Errorf(
            "dir", "can't change directory: %w", LastErrNo()
        ));
    }
    close(fd);

    return mkDir(z, new);
}

T2(int, Error) OpenAt(Value cwd, Value name, int flags, mode_t mode) {
    assert(VType(cwd) == VDir);

    Value found = {};
    defer { VRelease(found); }
    if (VType(name) == VXStr) {
        found = VDirGlobSingle(cwd, name);
        Error err = AS(found, Error);
        if (err.tab) {
            return (T2(int, Error)){ -1, err };
        }
        name = found;
    }

    assert(VIsStr(name));

    Arena a = {};
    char buf[512];
    ArenaAddSpan(&a, buf, sizeof(buf));
    defer { FreeArena(&a); }

    Str full = PathJoin(&a, VDirRef(cwd), VStrRef(&name));
    int fd = open(full.a, flags, mode);
    if (fd < 0) {
        Error err = LastErrNo();
        err = Errorf("open", "can't open %q: %w", full, err);
        return (T2(int, Error)){ -1, err };
    }
    return (T2(int, Error)){ fd };
}

/*
 * Globbing
 */

typedef struct {
    Bytes path;
    bool (*found)(void *self, int dirfd, ZStr name, ZStr fullpath);
    void *selfArg;
} GlobState;

static int compare(const void *a, const void *b, void *self) {
    return StrCompare(*(Str *)a, *(Str *)b);
}

static bool match(
    Str name,
    Str pattern // contains XSTR_STAR
) {
    // Check prefix
    isize star = StrIndexByte(pattern, XSTR_STAR);
    if (star == -1) {
        return StrEqual(name, pattern);
    }
    if (!StrHasPrefix(name, SUBSLICE(pattern, 0, star))) {
        return false;
    }
    name = SHIFT(name, star);
    pattern = SHIFT(pattern, star);

    // Check suffix
    star = StrLastIndexByte(pattern, XSTR_STAR);
    Str tail = SHIFT(pattern, star + 1);
    if (!StrHasSuffix(name, tail)) {
        return false;
    }
    name = SUBSLICE(name, 0, name.len - tail.len);
    pattern = SUBSLICE(pattern, 0, star);

    // Check stuff inside
    while (pattern.len > 0) {
        Str part = pattern;
        isize star = StrIndexByte(pattern, XSTR_STAR);
        if (star != -1) {
            part = SUBSLICE(pattern, 0, star);
            pattern = SHIFT(pattern, star + 1);
        } else {
            pattern = EmptyStr;
        }
        isize pos = StrIndex(name, part);
        if (pos == -1) {
            return false;
        }
        name = SHIFT(name, pos + part.len);
    }
    return true;
}

static bool skipError(int errid) {
    switch (errid) {
    case EACCES:
    case ENOENT:
    case ENOTDIR:
    case ELOOP:
        return true;
    default:
        return false;
    }
}

#if defined(O_PATH)
#   define O_TRAVERSE_DIR (O_PATH | O_DIRECTORY | O_CLOEXEC)
#elif defined(O_SEARCH)
#   define O_TRAVERSE_DIR (O_SEARCH | O_DIRECTORY | O_CLOEXEC)
#else
#   define O_TRAVERSE_DIR (O_RDONLY | O_DIRECTORY | O_CLOEXEC)
#endif

static Error glob(GlobState *state, int dirfd, Str xpattern) {
    Str target;
    bool mustBeDir;
    isize slash = StrIndexByte(xpattern, '/');
    if (slash != -1) {
        target = SUBSLICE(xpattern, 0, slash);
        xpattern = SHIFT(xpattern, slash + 1);
        mustBeDir = true;
    } else {
        target = xpattern;
        xpattern = EmptyStr;
        mustBeDir = false;
    }

    if (target.len == 0 && mustBeDir) {
        BytesWrite(&state->path, B("/\0"));
        state->path.len--;
        return glob(state, dirfd, xpattern);
    }

    if (target.len == 0 && xpattern.len == 0) {
        defer { close(dirfd); }
        Str dot = S(".\0");
        dot.len--;
        return state->found(state->selfArg, dirfd, dot, BytesToStr(state->path))
            ? ErrInterrupted : NoError;
    }

    if (StrIndexByte(target, XSTR_STAR) == -1) {
        defer { close(dirfd); }
        isize pos = state->path.len;
        BytesWrite(&state->path, StrToBytes(target));
        BytesWrite(&state->path, B("\0"));
        state->path.len--;
        ZStr name = BytesToStr(SHIFT(state->path, pos));

        if (mustBeDir) {
            int nextdirfd = openat(dirfd, name.a, O_TRAVERSE_DIR);
            if (nextdirfd == -1) {
                if (skipError(errno)) {
                    return NoError;
                }
                return Errorf(
                    "glob", "can't open directory %q: %w",
                    BytesToStr(state->path), LastErrNo()
                );
            }
            BytesWrite(&state->path, B("/\0"));
            state->path.len--;
            return glob(state, nextdirfd, xpattern);
        } else {
            struct stat statbuf;
            if (fstatat(dirfd, name.a, &statbuf, AT_SYMLINK_NOFOLLOW)) {
                if (skipError(errno)) {
                    return NoError;
                } else {
                    return Errorf(
                        "glob", "can't stat file %q: %w",
                        BytesToStr(state->path), LastErrNo()
                    );
                }
            }
            if (state->found(state->selfArg, dirfd, name, BytesToStr(state->path))) {
                return ErrInterrupted;
            }
            return NoError;
        }
    }

    int listfd = openat(dirfd, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (listfd < 0) {
        int err = errno;
        close(dirfd);
        if (skipError(err)) {
            return NoError;
        }
        return Errorf("glob", "can't list %q: %w", BytesToStr(state->path), ErrNo(err));
    }
    close(dirfd);
    dirfd = listfd;

    DIR *dir = fdopendir(dirfd);
    if (dir == NULL) {
        Error err = LastErrNo();
        close(dirfd);
        return Errorf("glob", "can't open %q: %w", BytesToStr(state->path), err);
    }

    Strs list = {};
    Arena a = {};
    defer {
        closedir(dir);
        FreeArena(&a);
        free(list.a);
    }

    struct dirent *item;
    while (errno = 0, (item = readdir(dir))) {
        if (mustBeDir
            && item->d_type != DT_DIR
            && item->d_type != DT_UNKNOWN
            && item->d_type != DT_LNK
        ) {
            continue;
        }
        Str name = InplaceStr(item->d_name);
        if (StrEqual(name, S(".")) || StrEqual(name, S(".."))) {
            continue;
        }
        if (StrHasPrefix(name, S(".")) && !StrHasPrefix(target, S("."))) {
            continue;
        }
        if (!match(name, target)) {
            continue;
        }
        APPEND(list, StrCopyNull(&a, name));
    }
    if (errno != 0) {
        return Errorf(
            "glob", "can't read directory %q: %w",
            BytesToStr(state->path), LastErrNo()
        );
    }

    if (list.len == 0) {
        return NoError;
    }
    QSORT(list, compare, NULL);

    isize base = state->path.len;
    for (i32 i = 0; i < list.len; i++) {
        state->path.len = base;
        BytesWrite(&state->path, StrToBytes(list.a[i]));
        if (!mustBeDir) {
            BytesWrite(&state->path, B("\0"));
            state->path.len--;
            if (state->found(state->selfArg, dirfd, list.a[i], BytesToStr(state->path))) {
                return ErrInterrupted;
            }
            continue;
        }

        BytesWrite(&state->path, B("/\0"));
        state->path.len--;

        int nextdirfd = openat(dirfd, list.a[i].a, O_TRAVERSE_DIR);
        if (nextdirfd == -1) {
            if (skipError(errno)) {
                continue;
            }

            Error err = LastErrNo();
            return Errorf(
                "glob", "can't open directory %q: %w",
                BytesToStr(state->path), err
            );
        }

        TRY(glob(state, nextdirfd, xpattern));
    }
    state->path.len = base;

    return NoError;
}

Error VDirGlobEx(
    Value cwd, Value pattern,
    bool found(void *self, int dirfd, ZStr name, ZStr fullpath),
    void *selfArg
) {
    assert(VIsStr(pattern) || VType(pattern) == VXStr);
    Str xpattern = VStrRef(&pattern);
    if (xpattern.len == 0) {
        return NoError;
    }

    GlobState state = {
        .found = found,
        .selfArg = selfArg,
    };
    defer { free(state.path.a); }

    ZStr pathToOpen;
    if (xpattern.a[0] == XSTR_TILDE) {
        xpattern = SHIFT(xpattern, 1);
        if (xpattern.len > 0 && xpattern.a[0] != '/') {
            return Errorf("glob", "~user syntax is not implemented yet");
        }

        char *home = getenv("HOME");
        if (home == NULL || *home == '\0') {
            home = "/";
        }

        int length = strlen(home);
        state.path = MAKE_SLICE(Bytes, length, length + 16);
        memmove(state.path.a, home, length);
        BytesWrite(&state.path, B("\0"));
        state.path.len--;

        if (xpattern.len > 0 && LAST(state.path) == '/') {
            xpattern = SHIFT(xpattern, 1);
        }

        pathToOpen = BytesToStr(state.path);
    } else if (xpattern.a[0] == '/') {
        xpattern = SHIFT(xpattern, 1);
        BytesWrite(&state.path, B("/\0"));
        state.path.len--;

        pathToOpen = BytesToStr(state.path);
    } else {
        pathToOpen = VDirRef(cwd);
    }

    if (StrIndexByte(xpattern, XSTR_STAR) == -1) {
        BytesWrite(&state.path, StrToBytes(xpattern));
        BytesWrite(&state.path, B("\0"));
        state.path.len--;
        found(selfArg, -1, EmptyStr, BytesToStr(state.path));
        return NoError;
    }

    int dirfd = open(pathToOpen.a, O_TRAVERSE_DIR);
    if (dirfd == -1) {
        return Errorf("glob", "can't open %q: %w", pathToOpen, LastErrNo());
    }
    return ErrSkip(glob(&state, dirfd, xpattern), ErrInterrupted);
}

typedef struct {
    bool (*found)(void *self, ZStr path);
    void *selfArg;
} globAdapterState;

static bool globAdapter(void *self, int dirfd, ZStr name, ZStr fullpath) {
    globAdapterState *state = self;
    return state->found(state->selfArg, fullpath);
}

Error VDirGlob(
    Value cwd, Value pattern,
    bool found(void *self, ZStr fullpath), void *selfArg
) {
    globAdapterState state = { found, selfArg };
    return VDirGlobEx(cwd, pattern, globAdapter, &state);
}

typedef struct {
    Value result;
    i32 count;
} singleGlobState;

static bool singleGlob(void *self, ZStr path) {
    singleGlobState *state = self;
    state->count++;
    if (state->count > 1) {
        return true;
    }

    state->result = MkStr(NULL, path);
    return false;
}

Value VDirGlobSingle(Value cwd, Value pattern) {
    singleGlobState state = {};
    Error err = VDirGlob(cwd, pattern, singleGlob, &state);
    if (err.tab) {
        VRelease(state.result);
        return PackIface(err);
    }
    if (state.count > 1) {
        VRelease(state.result);
        return PackIface(Errorf(
            "glob", "glob %v gives too many matches, expected exactly one",
            MkIface(ValueStrRawFormatter, &pattern)
        ));
    }
    return state.result;
}
