// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <errno.h>
#include <unistd.h>

#include "core/freer.h"
#include "core/hash.h"

#include "vm/alloc.h"
#include "vm/stream.h"
#include "vm/type_coproc.h"
#include "vm/value.h"
#include "vm/vm.h"

Value MkCoProc(VM *vm, Value CONSUME func, Value CONSUME input, Value CONSUME output) {
    if (!VZero(input) && VTypeTab(input)->AsSink == NULL) {
        Str name = VTypeName(input);
        VRelease(func);
        VRelease(input);
        VRelease(output);
        return PackIface(Errorf(
            "pipe", "%s can't be used an input for coproc", name
        ));
    }
    if (VTypeTab(output)->AsSource == NULL) {
        Str name = VTypeName(output);
        VRelease(func);
        VRelease(input);
        VRelease(output);
        return PackIface(Errorf(
            "pipe", "%s can't be used an output for coproc", name
        ));
    }
    SCoProc *s = (void *)ZAlloc(vm->zone, VCoProc, ZSIZEOF(SCoProc));
    InitThreadControl(&s->tc);
    VMNewThread(&s->vm, vm);
    MSet(&s->func,   func);
    MSet(&s->input,  input);
    MSet(&s->output, output);
    return (Value){ .ref = {
        .hdr = VTDTorHdr(VCoProc),
        .ptr = (void *)s,
    }};
}

Error vCoProcFormat(Value in, struct Format f, Writer w) {
    SCoProc *s = (void *)in.ref.ptr;
    return UNTIL_ERROR(
        FPutLit("(panic coproc ", w),
        VFormat(s->func.v, F(), w),
        FPutLit(")", w)
    );
}

Error vCoProcPretty(Value in, RichBlock b) {
    SCoProc *s = (void *)in.ref.ptr;
    return UNTIL_ERROR(
        RichPrint(b, "(panic coproc "),
        VPretty(s->func.v, b),
        RichPrint(b, ")")
    );
}

Error vCoProcClose(Value CONSUME in) {
    defer { VRelease(in); }

    SCoProc *s = (void *)in.ref.ptr;
    ThreadControlStop(&s->tc, TSCancelled);
    VClose(MBorrow(&s->input));
    VClose(MBorrow(&s->output));
    return NoError;
}

static void sCoProcFree(void *self) {
    SCoProc *s = self;
    MClean(&s->func);
    MClean(&s->input);
    MClean(&s->output);
    FreeVM(&s->vm);
    FreeThreadControl(&s->tc);
    ZFree(self);
}
IMPLEMENT_CUSTOM(Freer, VCoProcFreer, Stored)
    .Free = sCoProcFree,
END_IMPLEMENT

static void sCoProcFreeDec(void *stored) {
    SReleaseWithFreer(stored, &VCoProcFreer);
}
IMPLEMENT_CUSTOM(Freer, VCoProcFreerDec, Stored)
    .Free = sCoProcFreeDec,
END_IMPLEMENT

T3(SrcImp, ARCPtr, Error) vCoProcAsSource(Value CONSUME in) {
    SCoProc *s = (void *)in.ref.ptr;
    defer { VRelease(in); }

    return VTypeTab(s->output.v)->AsSource(MBorrow(&s->output));
}

T3(SinkImp, ARCPtr, Error) vCoProcAsSink(Value CONSUME in) {
    SCoProc *s = (void *)in.ref.ptr;
    defer { VRelease(in); }

    if (VZero(s->input.v)) {
        return (T3(SinkImp, ARCPtr, Error)){
            ._3 = Errorf("coproc", "coproc already has an input")
        };
    }

    return VTypeTab(s->input.v)->AsSink(MBorrow(&s->input));
}
