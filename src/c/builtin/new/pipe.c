// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"
#include "core/system.h"

#include "richtext/doc.h"
#include "vm/command.h"
#include "vm/stream.h"
#include "vm/type_pipe_proto.h"
#include "vm/type_streams_proto.h"

static Error newPipe(void *self, VM *vm) {
    defer { VMLeave(vm); }

    struct {
        Freer onFullClose;
        ARC1  readerARC;
        ARC1  writerARC;
        Pipe  pipe;
    } *p = NEW(*p);

    const u32 pipeSize = 4096 / sizeof(StreamItem);
    StreamItems ring = MAKE_SLICE(StreamItems, 0, pipeSize);
    p->onFullClose = MkIface(MallocFreer, (void *)ring.a);

    p->pipe = InitPipe(
        pipeSize, ring.a, MkIface(MallocFreer1, &p->onFullClose)
    );
    Pipe *pipe = &p->pipe;

    p->readerARC = MkARC(false, 1, MkIface(PipeReadFreer,  pipe));
    p->writerARC = MkARC(false, 1, MkIface(PipeWriteFreer, pipe));

    Value value = MkPipe(
        vm->zone,
        WrapSource(
            vm->zone,
            MkIface(PipeSrcImp, pipe),
            &p->readerARC.arc,
            MkIface(PipeReadCloser, pipe)
        ),
        WrapSink(
            vm->zone,
            MkIface(PipeSinkImp, pipe),
            &p->writerARC.arc,
            MkIface(PipeWriteCloser, pipe)
        )
    );
    TRY(AS(value, Error));
    return SinkPut(&vm->out, value);
}
TYPE_INFO_EMPTY_IFACE(NewPipeCmd);
IMPLEMENT_CUSTOM(Cmd, newPipeCmd, Empty)
    .selfTI = &NewPipeCmdEmptyTI,
    .Run = newPipe,
END_IMPLEMENT

const OptMapper NewPipeOpts = {
    .name = S("new pipe"),
    .summary = S("create a new value pipe"),
    .frame = { 0, 0 },
    .chain.cmd = { &newPipeCmd },
};
