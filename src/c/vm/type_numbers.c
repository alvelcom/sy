// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <math.h>

#include "core/defer.h"

#include "vm/value.h"

/*
 * VInt
 */
Error vBoolToJSON(Value in, Writer w) {
    return FPuts(in._bool.b ? S("true") : S("false"), w);
}
Error vBoolFormat(Value in, struct Format fmt, Writer w) {
    return FormatBool(w, fmt, in._bool.b);
}
Error vBoolPretty(Value in, RichBlock b) {
    return RichPrint(b, BOOL_STYLE, in._bool.b);
}


/*
 * VInt
 */
bool vIntEqual(Value a, Value b) {
    return a._int.i == b._int.i;
}
Error vIntToJSON(Value in, Writer w) {
    return FormatI64(w, F(), in._int.i);
}
Error vIntFormat(Value in, struct Format, Writer w) {
    ValueIntFmt fmt = in._int.fmt;
    if (in._int.i < 0) {
        TRY(FPutLit("-", w));
        in._int.i = -in._int.i;
    } else if (fmt.plus) {
        TRY(FPutLit("+", w));
    }
    switch (fmt.base) {
    case VIFDecimal:
        if (fmt.prefixZeroes) {
            TRY(FRepeat(S("0"), fmt.prefixZeroes, w));
        }
        return FormatI64(w, F(), in._int.i);
    case VIFBinary:
        return UNTIL_ERROR(
            FPutLit("0b", w),
            FRepeat(S("0"), fmt.prefixZeroes - 1, w),
            FormatI64(w, F(.verb='b'), in._int.i)
        );
    case VIFOctal:
        return UNTIL_ERROR(
            FPutLit("0c", w),
            FRepeat(S("0"), fmt.prefixZeroes - 1, w),
            FormatI64(w, F(.verb='o'), in._int.i)
        );
    case VIFHex:
        return UNTIL_ERROR(
            FPutLit("0x", w),
            FRepeat(S("0"), fmt.prefixZeroes - 1, w),
            FormatI64(w, F(.verb='x'), in._int.i)
        );
    case VIFHEX:
        return UNTIL_ERROR(
            FPutLit("0x", w),
            FRepeat(S("0"), fmt.prefixZeroes - 1, w),
            FormatI64(w, F(.verb='X'), in._int.i)
        );
    }
    Panicf("not reachable");
}
Error vIntPretty(Value in, RichBlock b) {
    ValueIntFmt fmt = in._int.fmt;
    if (likely(fmt.base == VIFDecimal && !fmt.plus && !fmt.prefixZeroes)) {
        return RichPrint(b, NUM_STYLE, in._int.i);
    }

    Bytes buf = LOCAL(Bytes, 256);
    TRY(vIntFormat(in, F(), MkIface(FixedBytesWriter, &buf)));
    return RichPrint(b, NUM_STYLE, BytesToStr(buf));
}

/*
 * VFloat
 */
Error vFloatToJSON(Value in, Writer w) {
    return FormatF64(w, F(), in._float.f);
}
Error vFloatFormat(Value in, struct Format, Writer w) {
    ValueFloatFmt fmt = in._float.fmt;
    if (isnormal(in._float.f)) {
        if (in._float.f < 0) {
            TRY(FPutLit("-", w));
            in._float.f = -in._float.f;
        } else if (fmt.plus) {
            TRY(FPutLit("+", w));
        }
        if (fmt.prefixZeroes) {
            TRY(FRepeat(S("0"), fmt.prefixZeroes, w));
        }
    }

    TRY(FormatF64(w, F(), in._float.f));

    if (isnormal(in._float.f) && fmt.suffixZeroes) {
        if (trunc(in._float.f) == in._float.f) {
            TRY(FPutLit(".", w));
        }
        TRY(FRepeat(S("0"), fmt.suffixZeroes, w));
    }
    return NoError;
}

Error vFloatPretty(Value in, RichBlock b) {
    Bytes buf = LOCAL(Bytes, 256);
    TRY(vFloatFormat(in, F(), MkIface(FixedBytesWriter, &buf)));
    return RichPrint(b, NUM_STYLE, BytesToStr(buf));
}

#define OP(name, out, ...)                                      \
    Value name(Zone *z, CONSUME Value a, CONSUME Value b) {     \
        return Mk ## out(__VA_ARGS__);                          \
    }                                                           \
    Error name ## Mut(Zone *z, MemValue *m, CONSUME Value b) {  \
        Value a = m->v;                                         \
        m->v = Mk ## out(__VA_ARGS__);                          \
        return NoError;                                         \
    }

static COLD Error mkIntOverflow(i64 a, i64 b, const char *op) {
    return Errorf(                            
        "overflow",                                     
        "integer overflow: %ld %zs %ld is too big to fit",
        a, op, b
    );                                                 
}
static COLD Value mkIntOverflowVal(i64 a, i64 b, const char *op) {
    return PackIface(mkIntOverflow(a, b, op));
}

#define OP_INT_OVERFLOW(name, func, op)                         \
    Value name(Zone *, CONSUME Value a, CONSUME Value b) {      \
        i64 tmp;                                                \
        if (unlikely(func(                                      \
            a._int.i, b._int.i, &tmp                            \
        ))) {                                                   \
            return mkIntOverflowVal(a._int.i, b._int.i, op);    \
        }                                                       \
        return MkInt(tmp);                                      \
    }                                                           \
    Error name ## Mut(Zone *, MemValue *m, CONSUME Value b) {   \
        i64 a = m->v._int.i;                                    \
        i64 tmp;                                                \
        if (unlikely(func(                                      \
            a, b._int.i, &tmp                                   \
        ))) {                                                   \
            return mkIntOverflow(a, b._int.i, op "=");          \
        }                                                       \
        m->v._int.i = tmp;                                      \
        return NoError;                                         \
    }


/*
 * Ints
 */
OP(ltInt,   Bool,  a._int.i <  b._int.i);
OP(lteInt,  Bool,  a._int.i <= b._int.i);
OP(gtInt,   Bool,  a._int.i >  b._int.i);
OP(gteInt,  Bool,  a._int.i >= b._int.i);
OP(eqInt,   Bool,  a._int.i == b._int.i);
OP(neqInt,  Bool,  a._int.i != b._int.i);
OP(idivInt, Int,   a._int.i /  b._int.i);
OP(modInt,  Int,   a._int.i %  b._int.i);
OP(divInt,  Float, (f64)a._int.i / (f64)b._int.i);
OP_INT_OVERFLOW(addInt, __builtin_add_overflow, "+");
OP_INT_OVERFLOW(subInt, __builtin_sub_overflow, "-");
OP_INT_OVERFLOW(mulInt, __builtin_mul_overflow, "*");

/*
 * Floats
 */
OP(ltFloat,   Bool,  a._float.f <  b._float.f);
OP(lteFloat,  Bool,  a._float.f <= b._float.f);
OP(gtFloat,   Bool,  a._float.f >  b._float.f);
OP(gteFloat,  Bool,  a._float.f >= b._float.f);
OP(eqFloat,   Bool,  a._float.f == b._float.f);
OP(neqFloat,  Bool,  a._float.f != b._float.f);
OP(addFloat,  Float, a._float.f +  b._float.f);
OP(subFloat,  Float, a._float.f -  b._float.f);
OP(mulFloat,  Float, a._float.f *  b._float.f);
OP(divFloat,  Float, a._float.f /  b._float.f);
OP(idivFloat, Float, trunc(a._float.f / b._float.f));
OP(modFloat,  Float, fmod(a._float.f, b._float.f));

static always_inline f64 int2float(Value v) {
    return v.type == VInt ? v._int.i : v._float.f;
}

OP(ltFloatCast,   Bool,  int2float(a) <  int2float(b));
OP(lteFloatCast,  Bool,  int2float(a) <= int2float(b));
OP(gtFloatCast,   Bool,  int2float(a) >  int2float(b));
OP(gteFloatCast,  Bool,  int2float(a) >= int2float(b));
OP(eqFloatCast,   Bool,  int2float(a) == int2float(b));
OP(neqFloatCast,  Bool,  int2float(a) != int2float(b));
OP(addFloatCast,  Float, int2float(a) +  int2float(b));
OP(subFloatCast,  Float, int2float(a) -  int2float(b));
OP(mulFloatCast,  Float, int2float(a) *  int2float(b));
OP(divFloatCast,  Float, int2float(a) /  int2float(b));
OP(idivFloatCast, Float, trunc(int2float(a) / int2float(b)));
OP(modFloatCast,  Float, fmod(int2float(a), int2float(b)));

Value powerFloatCast(Zone *z, CONSUME Value a, CONSUME Value b) {
    return MkFloat(pow(int2float(a), int2float(b)));
}

Value powerInt(Zone *z, CONSUME Value a, CONSUME Value b) {
    if (b._int.i < 0) {
        return powerFloatCast(z, a, b);
    }

    i64 cur = a._int.i, out = 1;
    for (u64 pwr = b._int.i;; ) {
        if (pwr & 1) {
            if (__builtin_mul_overflow(out, cur, &out)) {
                goto tooBig;
            }
        }
        pwr >>= 1;
        if (pwr == 0) {
            break;
        }
        if (__builtin_mul_overflow(cur, cur, &cur)) {
            goto tooBig;
        }
    }
    return MkInt(out);

tooBig:
    return PackIface(Errorf(
        "power", "integer overflow: %d ** %d: power is too big", a._int.i, b._int.i
    ));
}


/*
 * Bools
 */
OP(eqBool,  Bool, a._bool.b == b._bool.b);
OP(neqBool, Bool, a._bool.b != b._bool.b);
OP(andBool, Bool, a._bool.b && b._bool.b);
OP(orBool,  Bool, a._bool.b || b._bool.b);

static always_inline Tri v2Tri(Value v) {
    return VType(v) == VNull ? NotSet : (0b10 | (u8)v._bool.b);
}

static always_inline Value tri2V(Tri t) {
    return t == 0 ? MkNull : MkBool(t & 0b01);
}

Value VBoolNullAnd(Zone *z, CONSUME Value a, CONSUME Value b) {
    Tri ta = v2Tri(a);
    Tri tb = v2Tri(b);
    return tri2V(TriAnd(ta, tb));
}

Value VBoolNullOr(Zone *z, CONSUME Value a, CONSUME Value b) {
    Tri ta = v2Tri(a);
    Tri tb = v2Tri(b);
    return tri2V(TriOr(ta, tb));
}
