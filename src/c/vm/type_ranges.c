// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/defer.h"
#include "core/hash.h"

#include "vm/alloc.h"
#include "vm/value.h"

struct ALIGN32 SIntRange {
    STORED_HEADER;

    i64 begin, end;
    i64 len;
    i64 step;
};

union VIntRangeInline {
    Value v;
    struct {
        ValueTypeHdr type;
        i32 begin;
        i32 len;
        i32 step;
    };
};

static always_inline struct SIntRange getIntRange(Value in) {
    if (in.tag == VTPlain) {
        union VIntRangeInline range;
        range.v = in;
        return (struct SIntRange){
            .begin = range.begin,
            .end = range.begin + range.step * range.len,
            .step = range.step,
            .len = range.len,
        };
    } else {
        return *(struct SIntRange *)(void *)in.ref.ptr;
    }
}

u128 vIntRangeHash(Value in, u128 chain) {
    struct SIntRange range = getIntRange(in);
    
    u128 toHash[] = {
        { 0x23cf22154ab861ca, range.step },
        { range.begin, range.end },
    };

    return Hash((Bytes){ (void *)&toHash, sizeof(toHash) }, chain);
}

Error vIntRangeFormat(Value in, struct Format fmt, Writer w) {
    struct SIntRange range = getIntRange(in);

    if (range.begin == 0 && range.step == 1) {
        return FPrintf(w, "(range %ld)", range.end);
    } else if (range.step == 1) {
        return FPrintf(w, "(range %ld %ld)", range.begin, range.end);
    } else {
        return FPrintf(w, "(range %ld %ld %ld)", range.begin, range.end, range.step);
    }
}

Error vIntRangePretty(Value in, RichBlock b) {
    struct SIntRange range = getIntRange(in);

    if (range.begin == 0 && range.step == 1) {
        return RichPrint(b, "(range ", range.end, ")");
    } else if (range.step == 1) {
        return RichPrint(b, "(range ", range.begin, " ", range.end, ")");
    } else {
        return RichPrint(b, "(range ", range.begin, " ", range.end, " ", range.step, ")");
    }
}

Error vIntRangeIterate(Value CONSUME in, ValueIterator it) {
    struct SIntRange range = getIntRange(in);
    VRelease(in);

    if (range.step > 0) {
        for (i64 i = range.begin; i < range.end; i += range.step) {
            Error err = ICALL(it, Iterate, MkInt(i));
            if (err.tab) {
                return ErrSkip(err, ErrStop);
            }
        }
    } else {
        for (i64 i = range.begin; i > range.end; i += range.step) {
            Error err = ICALL(it, Iterate, MkInt(i));
            if (err.tab) {
                return ErrSkip(err, ErrStop);
            }
        }
    }

    return NoError;
}

isize vIntRangeLen(Value in) {
    struct SIntRange range = getIntRange(in);
    return range.len;
}

Value vIntRangeIn(Value in, Value el) {
    VTRY(EXPECT_VTYPE(el, VInt));
    isize idx = el._int.i;

    struct SIntRange range = getIntRange(in);
    idx -= range.begin;
    if (idx / range.step >= range.len) {
        return MkBool(false);
    }
    return MkBool(idx % range.step == 0);
}

Value vIntRangeIndexTake(Value in, isize idx) {
    struct SIntRange range = getIntRange(in);
    if (idx < 0) {
        idx += range.len;
    }
    if (idx < 0 || idx > range.len) {
        return PackIface(Errorf(
            "range", "bad index %ld for range with len %ld",
            idx, range.len
        ));
    }
    return MkInt(range.begin + range.step * idx);
}

Value vIntRangeIndex(Value CONSUME in, Value index) {
    defer { VRelease(in); }
    VTRY(EXPECT_VTYPE(index, VInt));
    i64 idx = index._int.i;
    return vIntRangeIndexTake(in, idx);
}

Value vIntRangeSlice(Value CONSUME in, Value vbegin, Value vend) {
    defer { VRelease(in); }
    VTRY(EXPECT_VTYPE(vbegin, VInt));
    VTRY(EXPECT_VTYPE(vend, VInt));
    i64 begin = vbegin._int.i, end = vend._int.i;

    struct SIntRange range = getIntRange(in);
    if (begin < 0) begin += range.len;
    if (end < 0)   end   += range.len;
    if (unlikely(begin > end || begin < 0 || end > range.len)) {
        return PackIface(Errorf(
            "range", "bad slice %ld..%ld for range with len %ld",
            begin, end, range.len
        ));
    }

    return MkIntRange(
        NULL,
        range.begin + begin*range.step,
        range.begin + end*range.step,
        range.step
    );
}


#define FITS(x, typ) ((x) > typ ## _MIN && (x) < typ ## _MAX)

Value MkIntRange(Zone *z, i64 begin, i64 end, i64 step) {
    assert(step != 0);

    i64 len = (end - begin + step + (step > 0 ? -1 : +1)) / step;

    if (FITS(begin, INT32) && FITS(len, INT32) && FITS(step, INT32)) {
        union VIntRangeInline range = {
            .type = { .tag = VTPlain, .type = VIntRange },
            .begin = begin,
            .len = len,
            .step = step,
        };
        return range.v;
    }

    struct SIntRange *s = (void *)ZAlloc(z, VIntRange, ZSIZEOF(struct SIntRange));
    s->begin = begin;
    s->end = end;
    s->step = step;
    s->len = len;

    return (Value){.ref = {
        .hdr = VTSPlainHdr(VIntRange),
        .ptr = (void *)s
    }};
}
