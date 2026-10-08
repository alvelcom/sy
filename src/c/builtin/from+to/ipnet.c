// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <stdio.h>

#include "core/bufread.h"

#include "vm/command.h"
#include "vm/type_ip_proto.h"
#include "vm/type_error.h"

static Error fromIPNet(void *self, VM *vm, i32 inLen) {
    assert(inLen == 1);
    if (VType(vm->argstack.a[0].v) == VIPNet) {
        return NoError;
    }

    Value in = MTake(&vm->argstack.a[0]);
    defer { VRelease(in); }
    if (!VIsStr(in)) {
        defer { VMArgsRestore(vm); }
        return MkVMError(vm, "IP address expected, but got ", VTypeName(in));
    }

    char buf[128];
    Str tmp = VStrRef(&in);
    if (tmp.len + 1 >= sizeof(buf)) {
        defer { VMArgsRestore(vm); }
        return MkVMError(vm, "string is too long (", tmp.len, "), IP is expected to be smaller");
    }
    memcpy(buf, tmp.a, tmp.len);
    buf[tmp.len] = 0;

    u32 a = 0, b = 0, c = 0, d = 0, prefix = 0;
    i32 parsed = 0;
    if (5 != sscanf(buf, "%u.%u.%u.%u/%u%n", &a, &b, &c, &d, &prefix, &parsed)) {
        defer { VMArgsRestore(vm); }
        return MkVMError(vm, "expected X.X.X.X/X format for an IPv4 network");
    }
    if (parsed < tmp.len) {
        defer { VMArgsRestore(vm); }
        return MkVMError(vm, "extra symbols after an IPv4 network");
    }
    if (a > 255 || b > 255 || c > 255 || d > 255) {
        defer { VMArgsRestore(vm); }
        return MkVMErrorf(
            vm, "one of the components of %u.%u.%u.%u is too big",
            a, b, c, d
        );
    }
    if (prefix > 32) {
        defer { VMArgsRestore(vm); }
        return MkVMErrorf(vm, "network prefix '%u' is too large", prefix);
    }

    vm->argstack.a[0].v = MkIPv4Net(a, b, c, d, prefix);
    return NoError;
}

static Error toIPNet(void *self, VM *vm, i32 inLen) {
    assert(inLen == 1);

    Value in = MTake(&IDX(vm->argstack, 0));
    defer { VRelease(in); }

    if (VType(in) != VIPNet) {
        VMArgsRestore(vm);
        return MkVMError(vm, "IP address expected, but got ", VTypeName(in));
    }

    Bytes out = ZBytes(vm->zone, 0);
    Error err = VIPNetFormatRaw(in, MkIface(BytesWriter, &out));
    if (err.tab) {
        free(out.a);
        return err;
    }
    vm->argstack.a[0].v = MkStrFromBytes(out);
    return NoError;
}

IMPLEMENT_CUSTOM(Cmd, FromSingleIPNetCmd, Empty)
    .RunStack = fromIPNet,
END_IMPLEMENT
IMPLEMENT_CUSTOM(Cmd, ToSingleIPNetCmd, Empty)
    .RunStack = toIPNet,
END_IMPLEMENT
IMPLEMENT_CUSTOM(FmtCmd, IPNetFmtCmd, Empty)
    .From = fromIPNet,
    .To = toIPNet,
END_IMPLEMENT
