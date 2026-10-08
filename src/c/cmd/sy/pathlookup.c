// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "pathlookup.h"

#include <dirent.h>
#include <sys/stat.h>
#include <sys/param.h>
#include <unistd.h>

#include "core/hash.h"
#include "core/str.h"
#include "core/strbuf.h"
#include "core/defer.h"
#include "core/fmt.h"
#include "core/reflection.h"

typedef struct {
    Str  name;
    ZStr path;
} ExeItem;
DEFINE_SLICE(ExeItem, ExeItems);

TYPE_INFO_FIELDS(ExeItem)
    TIFIELD(ExeItem, name, &StrTI),
    TIFIELD(ExeItem, name, &ZStrTI),
END_TYPE_INFO_FIELDS

/*
 * HashMapExe
 */
static always_inline PURE u64 HashMapExeHash(const Str *item) {
    return Hash(StrToBytes(*item), HashSeed).low;
}
static always_inline PURE bool HashMapExeEqual(const Str *a, const Str *b) {
    return StrEqual(*a, *b);
}
static always_inline void HashMapExeCopyKey(Str *dst, Str *src) {
    *dst = *src;
}
static always_inline void HashMapExeItemFree(Str *, ZStr *) {}

#define NAME  HashMapExe
#define KEY   Str
#define VALUE ZStr
#include "core/hashmap.inc"

static ExeItems appendDirItems(Arena *a, ExeItems list, Str dirName) {
    if (dirName.len == 0 || IDX(dirName, 0) != '/') {
        return list;
    }

    StrBuf sb = {};
    defer { free(sb.a); }
    StrBufWrite(&sb, dirName);
    if (LAST(sb) != '/') {
        StrBufWrite(&sb, S("/"));
    }

    isize base = sb.len;
    StrBufWrite(&sb, S("\0"));

    DIR *dir = opendir(sb.a);
    if (!dir) {
        return list;
    }
    defer { closedir(dir); }

    for (;;) {
        struct dirent *ent = readdir(dir);
        if (!ent) {
            break;
        }

        switch (ent->d_type) {
        default:
            continue;
        case DT_UNKNOWN:
        case DT_REG:
        case DT_LNK:
        }

        Str name = InplaceStr(ent->d_name);
        sb.len = base;
        StrBufWrite(&sb, name);
        StrBufWrite(&sb, S("\0"));

        if (0) {
            if (ent->d_type != DT_REG) {
                struct stat statInfo = {};
                if (stat(sb.a, &statInfo)) {
                    continue;
                }
                if (!S_ISREG(statInfo.st_mode)) {
                    continue;
                }
            }
            if (access(sb.a, X_OK)) {
                continue;
            }
        }

        ZStr fullpath = StrCopy(a, StrBufToStr(sb));
        APPEND(list, (ExeItem){
            .name = SUBSLICE(
                fullpath,
                fullpath.len - name.len - 1,
                fullpath.len - 1
            ),
            .path = fullpath
        });
    }
    return list;
}


static int compare(const void *a, const void *b, void *self) {
    return StrCompare(*(Str *)a, *(Str *)b);
}

PathCache NewPathCache(Arena *a, Strs dirs) {
    ExeItems items = {};
    defer { free(items.a); }
    for (i32 i = 0; i < dirs.len; i++) {
        items = appendDirItems(a, items, dirs.a[i]);
    }

    isize size = HASH_MAP_SIZE(HashMapExe, items.len);
    void *space = ArenaAlloc(a, 32, size);
    HashMapExe map = NewHashMapExe(space, size);
    Strs names = ARENA_MAKE_SLICE(a, Strs, 0, items.len);

    for (i32 i = items.len - 1; i >= 0; i--) {
        ExeItem item = items.a[i];
        ZStr *value = HashMapExeUpdate(map, &item.name);
        if (value->len == 0) {
            APPEND_LOCAL(names, item.name);
            *value = item.path;
        }
    }

    QSORT(names, compare, NULL);

    return (PathCache){ map.table, map.sizeExp, names };
}

