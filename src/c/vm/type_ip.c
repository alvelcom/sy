// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/defer.h"

#include "vm/value.h"

typedef union {
    Value v;
    struct {
        ValueTypeHdr type;
        u32 ip;
        u8 prefix; // only for VIPNet
    };
} VIPv4;

typedef struct ALIGN32 {
    STORED_HEADER;

    u8   prefix; // only for VIPNet
    u64  ip[2];
    char scope[];
} SIPv6;

Value MkIPv4(u8 a, u8 b, u8 c, u8 d) {
    u32 ip = 0;
    ip = ip << 8 | a;
    ip = ip << 8 | b;
    ip = ip << 8 | c;
    ip = ip << 8 | d;
    return (VIPv4){
        .type = { .tag = VTPlain, .type = VIP },
        .ip = ip
    }.v;
}

Value MkIPv4Net(u8 a, u8 b, u8 c, u8 d, u8 prefix) {
    assert(prefix < 33);
    VIPv4 ip;
    ip.v = MkIPv4(a, b, c, d);
    ip.prefix = prefix;
    ip.type = (ValueTypeHdr){ .tag = VTPlain, .type = VIPNet };
    return ip.v;
}

Error VIPFormatRaw(Value in, Writer w) {
    switch (in.tag) {
    case VTPlain: {
        u32 ip = ((VIPv4){ .v = in }).ip;
        return FPrintf(
            w, "%u.%u.%u.%u", 
            ip >> 24, (ip >> 16) & 0xFF, (ip >> 8) & 0xFF, ip & 0xFF
        );
    }
    case VTRef: {
        NOT_IMPLEMENTED();
        break;
    }
    default:
        Panicf("not reachable");
    }
}

Error VIPNetFormatRaw(Value in, Writer w) {
    switch (in.tag) {
    case VTPlain: {
        VIPv4 net = { .v = in };
        return FPrintf(
            w, "%u.%u.%u.%u/%u", 
            net.ip >> 24, (net.ip >> 16) & 0xFF,
            (net.ip >> 8) & 0xFF, net.ip & 0xFF, 
            net.prefix
        );
    }
    case VTRef: {
        NOT_IMPLEMENTED();
        break;
    }
    default:
        Panicf("not reachable");
    }
}

Error vIPFormat(Value in, struct Format fmt, Writer w) {
    return UNTIL_ERROR(
        FPutLit("\"", w),
        VIPFormatRaw(in, w),
        FPutLit("\":ip", w)
    );
}

Error vIPNetFormat(Value in, struct Format fmt, Writer w) {
    return UNTIL_ERROR(
        FPutLit("\"", w),
        VIPNetFormatRaw(in, w),
        FPutLit("\":ipnet", w)
    );
}

Value vIPNetIn(Value net_, Value ip_) {
    VTRY(EXPECT_VTYPE(ip_, VIP));

    switch (net_.tag) {
    case VTPlain: {
        assert(ip_.tag == VTPlain);
        VIPv4 net = { .v = net_ };
        VIPv4 ip  = { .v = ip_ };
        u32 mask = (u64)0xFFFFFFFF << (32 - net.prefix);
        return MkBool((net.ip&mask) == (ip.ip&mask));
    }
    case VTRef: {
        NOT_IMPLEMENTED();
        break;
    }
    default:
        Panicf("not reachable");
    }

}

Error vIPPretty(Value in, RichBlock b) {
    Bytes ip = LOCAL(Bytes, 128);
    TRY(VIPFormatRaw(in, MkIface(BytesWriter, &ip)));

    return RichPrint(b,
        S("\""),
        STR_STYLE, BytesToStr(ip),
        NO_BREAK, S("\":ip")
    );
}

Error vIPNetPretty(Value in, RichBlock b) {
    Bytes ip = LOCAL(Bytes, 128);
    TRY(VIPNetFormatRaw(in, MkIface(BytesWriter, &ip)));

    return RichPrint(b,
        S("\""),
        STR_STYLE, BytesToStr(ip),
        NO_BREAK, S("\":ipnet")
    );
}

Value vIPAddInt(Zone *z, CONSUME Value a, CONSUME Value b) {
    if (VType(a) == VInt) {
        SWAP(a, b);
    }

    switch (a.tag) {
    case VTPlain: {
        VIPv4 ip = { .v = a };
        ip.ip += b._int.i;
        return ip.v;
    }
    case VTRef: {
        NOT_IMPLEMENTED();
        break;
    }
    default:
        Panicf("not reachable");
    }
}

Value vIPSubInt(Zone *z, CONSUME Value a, CONSUME Value b) {
    switch (a.tag) {
    case VTPlain: {
        VIPv4 ip = { .v = a };
        ip.ip -= b._int.i;
        return ip.v;
    }
    case VTRef: {
        NOT_IMPLEMENTED();
        break;
    }
    default:
        Panicf("not reachable");
    }
}

Value vIPDivInt(Zone *z, CONSUME Value a, CONSUME Value b) {
    if (b._int.i < 0) {
        VRelease(a);
        return PackIface(Errorf(
            "ip", "can't use negative number as an IP network prefix"
        ));
    }

    u64 prefix = b._int.i;
    switch (a.tag) {
    case VTPlain: {
        if (prefix > 32) {
            return PackIface(Errorf(
                "ip", "can't use %d as an IP network prefix", prefix
            ));
        }

        VIPv4 net = { .v = a };
        u32 mask = (u64)0xFFFFFFFF << (32 - prefix);
        net.ip = net.ip & mask;
        net.prefix = prefix;
        net.type = (ValueTypeHdr){ .tag = VTPlain, .type = VIPNet };
        return net.v;
    }
    case VTRef: {
        NOT_IMPLEMENTED();
        break;
    }
    default:
        Panicf("not reachable");
    }
}
