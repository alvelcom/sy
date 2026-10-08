// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <stdio.h>

#include "core/bufread.h"

#include "vm/command.h"
#include "vm/type_ip_proto.h"
#include "vm/type_error.h"

static Error fromIP(void *self, VM *vm, i32 inLen) {
    assert(inLen == 1);
    if (VType(vm->argstack.a[0].v) == VIP) {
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

    u32 a = 0, b = 0, c = 0, d = 0;
    i32 parsed = 0;
    if (4 != sscanf(buf, "%u.%u.%u.%u%n", &a, &b, &c, &d, &parsed)) {
        defer { VMArgsRestore(vm); }
        return MkVMError(vm, "expected X.X.X.X format for IPv4");
    }
    if (parsed < tmp.len) {
        defer { VMArgsRestore(vm); }
        return MkVMError(vm, "extra symbols after IPv4");
    }
    if (a > 255 || b > 255 || c > 255 || d > 255) {
        VMArgsRestore(vm);
        return MkVMErrorf(
            vm, "one of the components of %u.%u.%u.%u is too big",
            a, b, c, d
        );
    }

    vm->argstack.a[0].v = MkIPv4(a, b, c, d);
    return NoError;
}

static Error toIP(void *self, VM *vm, i32 inLen) {
    assert(inLen == 1);

    Value in = MTake(&IDX(vm->argstack, 0));
    defer { VRelease(in); }

    if (VType(in) != VIP) {
        VMArgsRestore(vm);
        return MkVMError(vm, "IP address expected, but got ", VTypeName(in));
    }

    Bytes out = ZBytes(vm->zone, 0);
    Error err = VIPFormatRaw(in, MkIface(BytesWriter, &out));
    if (err.tab) {
        free(out.a);
        return err;
    }
    vm->argstack.a[0].v = MkStrFromBytes(out);
    return NoError;
}

IMPLEMENT_CUSTOM(Cmd, FromSingleIPCmd, Empty)
    .RunStack = fromIP,
END_IMPLEMENT
IMPLEMENT_CUSTOM(Cmd, ToSingleIPCmd, Empty)
    .RunStack = toIP,
END_IMPLEMENT
IMPLEMENT_CUSTOM(FmtCmd, IPFmtCmd, Empty)
    .From = fromIP,
    .To = toIP,
END_IMPLEMENT
