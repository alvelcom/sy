// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/defer.h"
#include "core/hash.h"
#include "core/bufread.h"

#include "richtext/rich.h"

#include "vm/value.h"
#include "vm/alloc.h"

struct ALIGN32 SVersion {
    STORED_NORMAL_HEADER;

    MemValue major;
    MemValue minor;
    MemValue patch;
    MemValue preRelease;
    MemValue build;
};


Value MkSemVer(
    Zone *z, i32 major, i32 minor, i32 patch, Str preRelease, Str build
) {
    if (preRelease.len > 0) {
        assert(preRelease.len > 1);
        assert(!StrHasPrefix(preRelease, S("-")));
    }
    if (build.len > 0) {
        assert(build.len > 1);
        assert(!StrHasPrefix(build, S("+")));
    }
    struct SVersion *s = (void *)ZAlloc(z, VVersion, ZSIZEOF(struct SVersion));
    s->refsBegin = ZOFFSETOF(struct SVersion, preRelease);
    s->refsEnd = ZSIZEOF(struct SVersion);
    s->major.v = MkInt(major);
    s->minor.v = MkInt(minor);
    s->patch.v = MkInt(patch);
    s->preRelease.v = MkEmptyStr;
    s->build.v = MkEmptyStr;

    if (preRelease.len > 0) {
        s->preRelease.v = MkStr(z, preRelease);
    }
    if (build.len > 0) {
        s->build.v = MkStr(z, build);
    }

    return (Value){.ref = {
        .hdr = VTNormalHdr(VVersion),
        .ptr = (void *)s
    }};
}

Error vVersionInnerFormat(Value in, Writer w) {
    struct SVersion *v = (void *)in.ref.ptr;

    TRY(FPrintf(
        w, "%ld.%ld.%ld",
        v->major.v._int.i, v->minor.v._int.i, v->patch.v._int.i
    ));
    Str preRelease = VStrRef(&v->preRelease.v);
    Str build = VStrRef(&v->build.v);
    if (preRelease.len > 0) {
        TRY(FPrintf(w, "-%s", preRelease));
    }
    if (build.len > 0) {
        TRY(FPrintf(w, "+%s", build));
    }
    return NoError;
}

u128 vVersionHash(Value in, u128 chain) {
    Bytes buf = LOCAL(Bytes, 128);
    SHOULD_PASS(vVersionInnerFormat(in, MkIface(FixedBytesWriter, &buf)));
    return Hash(buf, chain);
}

Error vVersionFormat(Value in, struct Format fmt, Writer w) {
    Bytes buf = LOCAL(Bytes, 128);
    TRY(vVersionInnerFormat(in, MkIface(FixedBytesWriter, &buf)));
    return FPrintf(w, "%q:semver", BytesToStr(buf));
}

Error vVersionToJSON(Value in, Writer w) {
    Bytes buf = LOCAL(Bytes, 128);
    TRY(vVersionInnerFormat(in, MkIface(FixedBytesWriter, &buf)));
    return FormatStr(w, F(.verb='q'), BytesToStr(buf));
}

Error vVersionPretty(Value in, RichBlock b) {
    Bytes buf = LOCAL(Bytes, 128);
    TRY(vVersionInnerFormat(in, MkIface(FixedBytesWriter, &buf)));

    return RichPrint(
        b,
        STR_STYLE, F(.verb='q'), BytesToStr(buf),
        S(":"),
        FMT_STYLE, S("semver")
    );
}

static Str2 strSplit2(Str s, u8 sep) {
    isize idx = StrIndexByte(s, sep);
    if (idx == -1) {
        return (Str2){ s, EmptyStr };
    }
    return (Str2){
        SUBSLICE(s, 0, idx),
        SHIFT(s, idx + 1),
    };
}

static i64 parseInt(Str s) {
    struct StrReader sr = { s };
    Error err = {};
    u64 out = ParseU64(MkIface(StrReader, &sr), &err);
    if (err.tab) {
        FREE(err);
        return -1;
    }
    return I64(out);
}

static i8 compareDotSeparated(Str a, Str b) {
    while (a.len != 0 && b.len != 0) {
        Str2 sa = strSplit2(a, '.');
        Str2 sb = strSplit2(b, '.');
        i64 ia = parseInt(sa._1);
        i64 ib = parseInt(sb._1);

        i8 cmp;
        if (ia >= 0 && ib >= 0) {
            cmp = CMP(ia, ib);
        } else if (ia == -1 && ib == -1) {
            cmp = StrCompare(sa._1, sb._1);
        } else {
            cmp = CMP(ia == -1, ib == -1);
        }

        if (cmp != 0) {
            return cmp;
        }

        a = sa._2;
        b = sb._2;
    }
    return CMP(a.len != 0, b.len != 0);
}

i8 vVersionCompare(Value a, Value b) {
    struct SVersion *va = (void *)a.ref.ptr;
    struct SVersion *vb = (void *)b.ref.ptr;

    if (va->major.v._int.i != vb->major.v._int.i) {
        return CMP(va->major.v._int.i, vb->major.v._int.i);
    }
    if (va->minor.v._int.i != vb->minor.v._int.i) {
        return CMP(va->minor.v._int.i, vb->minor.v._int.i);
    }
    if (va->patch.v._int.i != vb->patch.v._int.i) {
        return CMP(va->patch.v._int.i, vb->patch.v._int.i);
    }

    Str ra = VStrRef(&va->preRelease.v);
    Str rb = VStrRef(&vb->preRelease.v);
    if (ra.len > 0) { ra = SHIFT(ra, 1); }
    if (rb.len > 0) { rb = SHIFT(rb, 1); }
    if (ra.len == 0 || rb.len == 0) {
        return CMP(ra.len == 0, rb.len == 0);
    }
    return compareDotSeparated(ra, rb);
}


Value vVersionIndex(CONSUME Value in, Value key) {
    struct SVersion *v = (void *)in.ref.ptr;
    defer { VRelease(in); }

    if (!VIsStr(key)) {
        return PackIface(ErrBadKey);
    }
    Str s = VStrRef(&key);
    if (StrEqual(s, S("major"))) {
        return MBorrow(&v->major);
    }
    if (StrEqual(s, S("minor"))) {
        return MBorrow(&v->minor);
    }
    if (StrEqual(s, S("patch"))) {
        return MBorrow(&v->patch);
    }
    if (StrEqual(s, S("preRelease"))) {
        return MBorrow(&v->preRelease);
    }
    if (StrEqual(s, S("build"))) {
        return MBorrow(&v->build);
    }
    return PackIface(ErrBadKey);
}

Value vVersionIndexSet(Zone *z, Value CONSUME ver, Value key, Value CONSUME value) {
    if (VReadOnly(ver)) {
        Stored *copy = ZCloneNormal(z, VVersion, ver.ref.ptr);
        VRelease(ver);
        ver.ref.ptr = copy;
        ver.borrow = false;
    }
    struct SVersion *s = (void *)ver.ref.ptr;
    defer { VRelease(ver); }

    if (!VIsStr(key)) {
        return PackIface(ErrBadKey);
    }
    Str str = VStrRef(&key);
    if (StrEqual(str, S("major"))) {
        VTRY(EXPECT_VTYPE(value, VInt));
        MSet(&s->major, value);
    } else if (StrEqual(str, S("minor"))) {
        VTRY(EXPECT_VTYPE(value, VInt));
        MSet(&s->minor, value);
    }else  if (StrEqual(str, S("patch"))) {
        VTRY(EXPECT_VTYPE(value, VInt));
        MSet(&s->patch, value);
    } else if (StrEqual(str, S("preRelease"))) {
        VTRY(EXPECT_VSTR(value));
        MSet(&s->preRelease, value);
    } else if (StrEqual(str, S("build"))) {
        VTRY(EXPECT_VSTR(value));
        MSet(&s->build, value);
    } else {
        return PackIface(ErrBadKey);
    }

    Value result = ver;
    ver = MkNull;
    return result;
}
