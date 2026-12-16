// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <fcntl.h>
#include <errno.h>

#include "core/reflection.h"
#include "core/system.h"

#include "richtext/doc.h"
#include "vm/command.h"
#include "vm/type_fd_proto.h"

static Error newOSPipe(void *self, VM *vm) {
    defer { VMLeave(vm); }

    int fds[2];
    if (pipe2(fds, O_CLOEXEC)) {
        return LastErrNo();
    }

    TRY(SinkPut(&vm->out, MkVFD(vm->zone, fds[0], false)));
    TRY(SinkPut(&vm->out, MkVFD(vm->zone, fds[1], true)));
    return NoError;
}
TYPE_INFO_EMPTY_IFACE(NewOSPipeCmd);
IMPLEMENT_CUSTOM(Cmd, newOSPipeCmd, Empty)
    .selfTI = &NewOSPipeCmdEmptyTI,
    .Run = newOSPipe,
END_IMPLEMENT

const OptMapper NewOSPipeOpts = {
    .name = S("new os-pipe"),
    .summary = S("create a new system pipe"),
    .frame = { 0, 0 },
    .chain.cmd = { &newOSPipeCmd },
};
