// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "formatter/txtar.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "core/defer.h"

typedef struct TxTarFile {
    Str name;
    char *addr;
    size_t len;
} TxTarFile;
DEFINE_SLICE(TxTarFile, TxTarFiles);

typedef struct TxTar {
    char *addr;
    size_t len;

    size_t preamble;

    size_t scanPos;
    TxTarFiles files;
} TxTar;

static Str findHeader(TxTar *t, size_t start);

TxTar *OpenTxTar(const char *filepath) {
    int fd = open(filepath, O_RDONLY | O_CLOEXEC);
    if (fd == -1) {
        return NULL;
    }
    defer { close(fd); };

    struct stat stat;
    if (fstat(fd, &stat) == -1) {
        return NULL;
    }

    // TODO: Switch to MAP_SHARED and handle changes more gracefully
    char *addr = mmap(NULL, stat.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (addr == NULL) {
        return NULL;
    }

    TxTar *out = malloc(sizeof(TxTar));
    *out = (TxTar) {
        .addr = addr,
        .len  = stat.st_size,
    };

    Str hdr = findHeader(out, 0);
    if (hdr.a == NULL) {
        out->preamble = out->len;
    } else {
        out->preamble = hdr.a - out->addr - 1;
    }
    out->scanPos = out->preamble;

    return out;
}

void TxTarFree(TxTar *t) {
    assert(t != 0);
    munmap(t->addr, t->len);
    free(t->files.a);
    free(t);
}

Str TxTarPreamble(TxTar *t) {
    assert(t != 0);
    assert(t->preamble < LONG_MAX);
    return (Str){
        .a = t->addr,
        .len = t->preamble,
    };
}

Str TxTarGet(TxTar *t, Str name);

static Str findHeader(TxTar *t, usize start) {
    assert(t != 0);
    if (start >= t->len) return (Str){0};
    usize i = start;

    // this loop looks for "\n-- FILENAME --\n", the FILENAME part can itself
    // contain spaces or tabs, but not newlines.
    //
    // Occasionally files will be really big, hence there is some effort
    // to make search for the first "\n-- " faster.
    const union { char s[4]; u32 u; } needle = { .s = "\n-- " };
    while (i + 4 + 4 < t->len) {
        // 1. find "\n--"
        u64 b = ((u64)*(u32*)(t->addr + i) << 32) + *(u32 *)(&t->addr[i + 4]);
        u8 b0 = (b >> 32 & 0xFFFFFFFF) == needle.u;
        u8 b1 = (b >> 24 & 0xFFFFFFFF) == needle.u;
        u8 b2 = (b >> 16 & 0xFFFFFFFF) == needle.u;
        u8 b3 = (b >> 8  & 0xFFFFFFFF) == needle.u;
        if (!b0 && !b1 && !b2 && !b3) {
            i += 4;
            continue;
        }

        // 2. find the end of the current line
        i += b1 + b2*2 + b3*3 + 1;

        size_t endLine = i;
        while (t->addr[endLine] != '\n') {
            endLine++;
            if (endLine == t->len) return (Str){0};
        }

        // 3. ensure it ends with " --\n"
        u8 e0 = t->addr[endLine - 3] == ' ';
        u8 e1 = t->addr[endLine - 2] == '-';
        u8 e2 = t->addr[endLine - 1] == '-';
        u8 e3 = t->addr[endLine - 0] == '\n';
        if (e0 + e1 + e2 + e3 != 4) {
            i = endLine+1;
            continue;
        }

        return (Str){
            .a = t->addr + i,
            .len = endLine - i,
        };
    }
    
    return (Str){0};
}

static bool advance(TxTar *t) {
    assert(t != 0);
    if (t->scanPos == t->len) return false;

    Str hdr = findHeader(t, t->scanPos);
    if (hdr.a == 0) {
        t->scanPos = t->len;
        return false;
    }

    t->scanPos = hdr.a - t->addr + hdr.len + 1;
    hdr.a   += sizeof("-- ") - 1;
    hdr.len -= sizeof("-- ") - 1 + sizeof(" --") - 1;

    TxTarFile file = {
        .name = StrTrimSpaces(hdr),
        .addr = t->addr + t->scanPos,
        .len  = -1,
    };

    Str nextHdr = findHeader(t, t->scanPos);
    if (nextHdr.a == 0) {
        // the rest of the arcive is the current file
        file.len = t->len - t->scanPos;
    } else {
        file.len = nextHdr.a - file.addr - 1;
    }
    t->scanPos += file.len;

    APPEND(t->files, file);
    return true;
}

Str TxTarFileStr(TxTar *t, TxTarFile file) {
    assert(file.len <= UINT32_MAX);
    return (Str) {
        .a   = file.addr,
        .len = file.len,
    };
}

Str TxTarGet(TxTar *t, Str name) {
    assert(t != 0);
    assert(name.a != 0);

    for (int i = 0; i < t->files.len; i++) {
        if (StrEqual(name, t->files.a[i].name)) {
            return TxTarFileStr(t, t->files.a[i]);
        }
    }

    while (advance(t)) {
        TxTarFile file = LAST(t->files);
        if (StrEqual(name, file.name)) {
            return TxTarFileStr(t, file);
        }
    }

    return (Str){0};
}

