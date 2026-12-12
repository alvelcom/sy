// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <errno.h>
#include <math.h>

#include "core/defer.h"
#include "core/bufread.h"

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

Value MkIntFromStr(Str original) {
    Str str = original;
    ValueIntFmt fmt = {};
    i64 sign = 1;
    if (StrHasPrefix(str, S("-"))) {
        str = SHIFT(str, 1);
        sign = -1;
    } else if (StrHasPrefix(str, S("+"))) {
        str = SHIFT(str, 1);
        fmt.plus = true;
    }

    i64 base = 10;
    if (StrHasPrefix(str, S("0x"))) {
        str = SHIFT(str, 2);
        base = 16;
        fmt.base = VIFHex;
        if (StrIndexAny(str, S("ABCDEF")) != -1) {
            fmt.base = VIFHEX;
        }
        fmt.prefixZeroes = 1;
    } else if (StrHasPrefix(str, S("0b"))) {
        base = 2;
        str = SHIFT(str, 2);
        fmt.base = VIFBinary;
        fmt.prefixZeroes = 1;
    } else if (StrHasPrefix(str, S("0o"))) {
        base = 8;
        str = SHIFT(str, 2);
        fmt.base = VIFOctal;
        fmt.prefixZeroes = 1;
    }
    
    while (str.len > 1) {
        if (str.a[0] == '_') {
            str = SHIFT(str, 1);
            continue;
        } else if (str.a[0] != '0') {
            break;
        }
        str = SHIFT(str, 1);
        fmt.prefixZeroes++;
        if (fmt.prefixZeroes > 64) {
            return PackIface(Errorf(
                "number", "too many zeroes in %q", original
            ));
        }
    }

    if (str.len == 0) {
        return PackIface(Errorf("number", "bad number %q", original));
    }

    i64 whole = 0;
    for (isize i = 0; i < str.len; i++) {
        if (str.a[i] == '_') {
            continue;
        }

        i32 digit = 0;
        Error err = HexDigit(str.a[i], &digit);
        if (err.tab) {
            return PackIface(err);
        }
        if (digit >= base) {
            return PackIface(Errorf(
                "number", "bad digit '%c'", str.a[i]
            ));
        }
        i64 tmp = 0;
        if (__builtin_mul_overflow(whole, base, &tmp) ||
            __builtin_add_overflow(tmp, digit, &whole)
        ) {
            return PackIface(Errorf(
                "number", "integer is too large %q", original
            ));
        }
    }

    Value num = MkInt(sign * whole);
    num._int.fmt = fmt;
    return num;
}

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
Value MkFloatFromStr(Str original) {
    Str str = original;

    char *end = NULL;
    errno = 0;
    f64 num = strtod(str.a, &end);
    if (errno) {
        Error err = LastErrNo();
        return PackIface(Errorf(
            "number", "can't parse %q: %w", original, err
        ));
    }
    if (end != str.a + str.len) {
        return PackIface(Errorf(
            "number", "can't parse a float, extra symbols at the end: %s", original
        ));
    }

    ValueFloatFmt fmt = {};
    if (StrHasPrefix(str, S("-"))) {
        str = SHIFT(str, 1);
    } else if (StrHasPrefix(str, S("+"))) {
        str = SHIFT(str, 1);
        fmt.plus = true;
    }
    if (StrHasPrefix(str, S("0x"))) {
        str = SHIFT(str, 2);
        fmt.hex = true;
        fmt.HEX = -1 != StrIndexAny(str, S("ABCDEF"));
    }

    i32 beforeDot = 0;
    for (isize i = 0; i < str.len; i++) {
        switch (str.a[i]) {
        case '0' ... '9':
        case 'A' ... 'D': case 'F':
        case 'a' ... 'd': case 'f':
            fmt.precision++;
            continue;
        case 'e': case 'E': {
            if (fmt.hex) {
                fmt.precision++;
                continue;
            } else {
                fmt.exp = true;
                fmt.EXP = str.a[i] == 'E';
                i = str.len;
                break;
            }
        }
        case 'p': case 'P': {
            fmt.exp = true;
            fmt.EXP = str.a[i] == 'P';
            i = str.len;
            break;
        }

        case '.':
            beforeDot = fmt.precision;
        case '_':
            continue;
        }
        assert(fmt.precision < 255);
    }
    if (fmt.exp) {
        fmt.precision -= 1;
    } else {
        fmt.precision -= beforeDot;
    }
    Value result = MkFloat(num);
    result._float.fmt = fmt;
    return result;
}

Error vFloatToJSON(Value in, Writer w) {
    return FormatF64(w, F(), in._float.f);
}

Error vFloatFormat(Value in, struct Format, Writer w) {
    ValueFloatFmt fmt = in._float.fmt;
    if (isnormal(in._float.f)) {
        if (in._float.f > 0 && fmt.plus) {
            TRY(FPutLit("+", w));
        }
    }

    struct Format f = F();
    if (fmt.precision > 0) {
        f.precision = fmt.precision;
        f.approx = false;
    }
    if (fmt.hex) {
        f.verb = fmt.EXP ? 'A' : 'a';
    } else if (fmt.exp) {
        f.verb = fmt.EXP ? 'E' : 'e';
    } else {
        f.verb = 'f';
    }

    return FormatF64(w, f, in._float.f);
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
OP(idivInt, Int,   a._int.i /  b._int.i);
OP(modInt,  Int,   a._int.i %  b._int.i);
OP(divInt,  Float, (f64)a._int.i / (f64)b._int.i);
OP_INT_OVERFLOW(addInt, __builtin_add_overflow, "+");
OP_INT_OVERFLOW(subInt, __builtin_sub_overflow, "-");
OP_INT_OVERFLOW(mulInt, __builtin_mul_overflow, "*");

i8 vIntCompare(Value a, Value b) { return CMP(a._int.i, b._int.i); }

/*
 * Floats
 */
OP(addFloat,  Float, a._float.f +  b._float.f);
OP(subFloat,  Float, a._float.f -  b._float.f);
OP(mulFloat,  Float, a._float.f *  b._float.f);
OP(divFloat,  Float, a._float.f /  b._float.f);
OP(idivFloat, Float, trunc(a._float.f / b._float.f));
OP(modFloat,  Float, fmod(a._float.f, b._float.f));

i8 vFloatCompare(Value a, Value b) { return CMP(a._int.i, b._int.i); }

static always_inline f64 int2float(Value v) {
    return v.type == VInt ? v._int.i : v._float.f;
}

Value cmpFloatCast(Zone *, Value a, Value b) { return MkInt(CMP(int2float(a), int2float(b))); }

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
OP(andBool, Bool, a._bool.b && b._bool.b);
OP(orBool,  Bool, a._bool.b || b._bool.b);

static always_inline Tri v2Tri(Value v) {
    return VType(v) == VNull ? NotSet : (0b10 | (u8)v._bool.b);
}

static always_inline Value tri2V(Tri t) {
    return t == 0 ? MkNull : MkBool(t & 0b01);
}

i8 vBoolCompare(Value a, Value b) { return CMP(v2Tri(a), v2Tri(b)); }
Value vBoolCmp(Zone *z, Value CONSUME a, Value CONSUME b) {
    return MkInt(vBoolCompare(a, b));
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
