// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "core/reflection.h"

#include "vm/command.h"
#include "vm/type_datetime_proto.h"
#include "vm/type_error.h"

static Error osStat(void *self, VM *vm) {
    Arena a = {};
    defer { FreeArena(&a); }
    defer { VMLeave(vm); }

    Value file = MTake(&vm->stack.a[0]);
    defer { VRelease(file); }

    T2(int, Error) ret = OpenAt(vm->cwd.v, file, O_CLOEXEC, 0644);
    if (ret._2.tab) {
        return ret._2;
    }
    defer { close(ret._1); }

    struct stat s = {};
    if (fstat(ret._1, &s)) {
        return LastErrNo();
    }

    MemValue out = { MkMap(vm->zone, 2) };

    struct timespec mtime;
#   if !defined(__MACH__)
        mtime = s.st_mtim;
#   else
        mtime = s.st_mtimespec;
#   endif

    MMapSet(vm->zone, &out, MkIStrLit("size"), MkInt(s.st_size));
    MMapSet(vm->zone, &out, MkIStrLit("modified"), MkTimeFromTimeSpec(mtime));
    return SinkPut(&vm->out, out.v);
}


TYPE_INFO_EMPTY_IFACE(OSStatCmd);
IMPLEMENT_CUSTOM(Cmd, osStatCmd, Empty)
    .selfTI = &OSStatCmdEmptyTI,
    .Run = osStat,
END_IMPLEMENT

OptMapper OSStatOpts = {
    .name = S("os stat"),
    .summary = S("file status info"),
    .frame = { 1, 0 },
    .cmd = { &osStatCmd },
    .groups = CONST_SLICE(ArgGroups, {
        .head = CONST_SLICE(ArgDsts,
            { .varLoc = MkLocalVarLoc(0), .name = S("filename") }
         ),
    }),
};
