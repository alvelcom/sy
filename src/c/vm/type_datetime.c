// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <errno.h>

#include "core/defer.h"
#include "core/fmt.h"

#include "richtext/rich.h"

#include "vm/value.h"

const TimeZone LocalTimeZone = { S("local") };
const TimeZone UTCTimeZone = { S("UTC") };

union VTime {
    Value v;
    struct {
        ValueTypeHdr type;
        i64 wallclock;
    };
};

union VDuration {
    Value v;
    struct {
        ValueTypeHdr type;
        duration d;
    };
};

Value MkTime(
    i32 year, i32 month, i32 day,
    i32 hour, i32 minute, i32 second,
    i32 nanoseconds,
    const TimeZone *tz
) {
    struct tm tm = {
        .tm_year = year - 1900,
        .tm_mon = month,
        .tm_mday = day,
        .tm_hour = hour,
        .tm_min = minute,
        .tm_sec = second,
        .tm_isdst = -1,
    };
    time_t t = -1;
    if (tz == &UTCTimeZone) {
        t = timegm(&tm);
    } else if (!tz || tz == &LocalTimeZone) {
        t = mktime(&tm);
    }

    if (ABS(t) > (INT64_MAX / (i64)1e9)) {
        return PackIface(Errorf(
            "datetime",
            "datetime: date %d-%02d-%02d is too big to fit",
            year, month, day
        ));
    }

    union VTime out = {
        .type = { .tag = VTPlain, .type = VTime },
        .wallclock = t * (i64)1e9 + nanoseconds
    };
    return out.v;
}

Value MkTimeFromTimeSpec(struct timespec t) {
    union VTime out = {
        .type = { .tag = VTPlain, .type = VTime },
        .wallclock = t.tv_sec * (i64)1e9 + t.tv_nsec,
    };
    return out.v;
}

Value MkNow(const TimeZone *tz) {
    assert(tz == NULL || tz == &LocalTimeZone);

    struct timespec t = {};
    if (clock_gettime(CLOCK_REALTIME, &t)) {
        Panicf("can't get time: %w", LastErrNo());
    }
    return MkTimeFromTimeSpec(t);
}

static inline struct tm toTM(Value v, const TimeZone *tz) {
    union VTime in;
    in.v = v;
    time_t now = in.wallclock / (i64)1e9;
    struct tm out = {};
    if (!tz || tz == &LocalTimeZone) {
        localtime_r(&now, &out);
    } else if (tz == &UTCTimeZone) {
        gmtime_r(&now, &out);
    } else {
        Panicf("datetime: only UTC and localtime zones are supported");
    }
    return out;
}

static inline i32 nanos(Value v) {
    union VTime in;
    in.v = v;
    return in.wallclock % (i64)1e9;
}

Error VTimeWrite(Value in, const TimeZone *tz, Writer w) {
    struct tm tm = toTM(in, tz);
    struct Format w2 = F(.width=2, .zero=1);
    return FPrint(
        w,
        tm.tm_year + 1900, "-", w2, tm.tm_mon + 1, "-", w2, tm.tm_mday,
        " ",
        w2, tm.tm_hour, ":", w2, tm.tm_min, ":",
        F(.width=7, .precision=4, .zero=1, .approx=1),
        (f64)tm.tm_sec + (f64)nanos(in) / 1e9
    );
}

static Error writeFullTime(Value in, Writer w) {
    struct tm tm = toTM(in, &LocalTimeZone);
    struct Format w2 = F(.width=2, .zero=1);
    return FPrint(
        w,
        tm.tm_year + 1900, "-", w2, tm.tm_mon + 1, "-", w2, tm.tm_mday,
        " ",
        w2, tm.tm_hour, ":", w2, tm.tm_min, ":", w2, tm.tm_sec,
        ".", F(.width=9, .zero=1), nanos(in),
        " ",
        tm.tm_zone
    );
}


Error vTimeFormat(Value in, struct Format, Writer w) {
    Bytes buf = LOCAL(Bytes, 32);
    TRY(VTimeWrite(in, &LocalTimeZone, MkIface(FixedBytesWriter, &buf)));
    return FPrint(w, F(.verb='q'), BytesToStr(buf), S(":local"));
}

Error vTimePretty(Value in, RichBlock b) {
    Bytes buf = LOCAL(Bytes, 32);
    TRY(VTimeWrite(in, &LocalTimeZone, MkIface(FixedBytesWriter, &buf)));
    return RichPrint(
        b,
        STR_STYLE, F(.verb='q'), BytesToStr(buf),
        NO_BREAK, ":local"
    );
}

Error vTimeToJSON(Value in, Writer w) { 
    return UNTIL_ERROR(
        FPutLit("\"", w),
        writeFullTime(in, w),
        FPutLit("\"", w)
    );
}

/*
 * Duration
 */

duration VDurationDuration(Value in) {
    union VDuration tmp;
    tmp.v = in;
    return tmp.d;
}

Value MkDuration(duration d) {
    return ((union VDuration){
        .type = { .tag = VTPlain, .type = VDuration },
        .d = d,
    }).v;
}

Error durationWrite(Value in, Writer w) {
    union VDuration tmp;
    tmp.v = in;
    duration d = tmp.d;

    Str sign = S("");
    if (d < 0) {
        sign = S("-");
        d = -d;
    }

    if (d < Second) {
        if (d >= Millisecond) {
            return FPrint(w, sign, (f64)d / (f64)Millisecond, "ms");
        } else if (d >= Microsecond) {
            return FPrint(w, sign, (f64)d / (f64)Microsecond, "µs");
        } else if (d >= Nanosecond) {
            return FPrint(w, sign, (i32)d, "ns");
        } else {
            return FPrint(w, "0s");
        }
    }

    i32 hour = d / Hour;
    d %= Hour;
    i32 minute = d / Minute;
    d %= Minute;
    f64 second = (f64)d / (f64)Second;

    if (hour) {
        return FPrint(w, sign, hour, "h", minute, "m", second, "s");
    } else if (minute) {
        return FPrint(w, sign, minute, "m", second, "s");
    } else {
        return FPrint(w, sign, second, "s");
    }
}

u64   vDurationHash(Value in)             { NOT_IMPLEMENTED(); }
Error vDurationToJSON(Value in, Writer w) {
    return UNTIL_ERROR(
        FPutLit("\"", w),
        durationWrite(in, w),
        FPutLit("\"", w)
    );
}
Error vDurationFormat(Value in, struct Format, Writer w) {
    duration dur = VDurationDuration(in);

    if (dur == 0 || (dur > 100*Millisecond && dur < Minute)) {
        return FPrint(w, (f64)dur / (f64)Second, ":s");
    } else if (dur < Microsecond) {
        return FPrint(w, dur, ":ns");
    } else if (dur < Millisecond) {
        return FPrint(w, (f64)dur / (f64)Microsecond, ":µs");
    } else if (dur < Second) {
        return FPrint(w, (f64)dur / (f64)Millisecond, ":ms");
    }

    Bytes buf = LOCAL(Bytes, 32);
    TRY(durationWrite(in, MkIface(FixedBytesWriter, &buf)));
    return UNTIL_ERROR(
        FPutLit("\"", w),
        durationWrite(in, w),
        FPutLit("\":duration", w)
    );
}

Error vDurationPretty(Value in, RichBlock b) {
    duration dur = VDurationDuration(in);

    if (dur == 0 || (dur > 100*Millisecond && dur < Minute)) {
        return RichPrint(
            b,
            NUM_STYLE, (f64)dur / (f64)Second,
            ":", FMT_STYLE, "s"
        );
    } else if (dur < Microsecond) {
        return RichPrint(
            b,
            NUM_STYLE, dur,
            ":", FMT_STYLE, "ns"
        );
    } else if (dur < Millisecond) {
        return RichPrint(
            b,
            NUM_STYLE, (f64)dur / (f64)Microsecond,
            ":", FMT_STYLE, "µs"
        );
    } else if (dur < Second) {
        return RichPrint(
            b,
            NUM_STYLE, (f64)dur / (f64)Millisecond,
            ":", FMT_STYLE, "ms"
        );
    }

    Bytes buf = LOCAL(Bytes, 32);
    TRY(durationWrite(in, MkIface(FixedBytesWriter, &buf)));
    return RichPrint(
        b,
        STR_STYLE, F(.verb='q'), BytesToStr(buf),
        ":", FMT_STYLE, "duration"
    );
}

/*
 * Operations
 */

Value vTimeEq(Zone *, Value CONSUME a, Value CONSUME b) {
    union VTime ta, tb;
    ta.v = a;
    tb.v = b;
    return MkBool(ta.wallclock == tb.wallclock);
}

Value vTimeNEq(Zone *, Value CONSUME a, Value CONSUME b) {
    union VTime ta, tb;
    ta.v = a;
    tb.v = b;
    return MkBool(ta.wallclock != tb.wallclock);
}

Value vTimeSub(Zone *z, Value CONSUME a, Value CONSUME b) {
    union VTime ta, tb;
    ta.v = a;
    tb.v = b;
    return ((union VDuration){
        .type = { .tag = VTPlain, .type = VDuration },
        .d = ta.wallclock - tb.wallclock,
    }).v;
}

Value vTimeDurationAdd(Zone *z, Value CONSUME a, Value CONSUME b) {
    if (VType(b) == VTime) {
        SWAP(a, b);
    }
    union VTime time;
    union VDuration dur;
    time.v = a;
    dur.v = b;
    return ((union VTime){
        .type = { .tag = VTPlain, .type = VTime },
        .wallclock = time.wallclock + dur.d,
    }).v;
}

Value vTimeDurationSub(Zone *z, Value CONSUME a, Value CONSUME b) {
    union VTime time;
    union VDuration dur;
    time.v = a;
    dur.v = b;
    return ((union VTime){
        .type = { .tag = VTPlain, .type = VTime },
        .wallclock = time.wallclock - dur.d,
    }).v;
}

Value vDurationAdd(Zone *z, Value CONSUME a, Value CONSUME b) {
    union VDuration da, db;
    da.v = a;
    db.v = b;
    return ((union VDuration){
        .type = { .tag = VTPlain, .type = VDuration },
        .d = da.d + db.d,
    }).v;
}

Error vDurationAddMut(Zone *z, MemValue *m, Value CONSUME b) {
    union VDuration da, db;
    da.v = m->v;
    db.v = b;
    m->v = ((union VDuration){
        .type = { .tag = VTPlain, .type = VDuration },
        .d = da.d + db.d,
    }).v;
    return NoError;
}

Value vDurationSub(Zone *z, Value CONSUME a, Value CONSUME b) {
    union VDuration da, db;
    da.v = a;
    db.v = b;
    return ((union VDuration){
        .type = { .tag = VTPlain, .type = VDuration },
        .d = da.d - db.d,
    }).v;
}

Value vDurationFloatMul(Zone *z, Value CONSUME a, Value CONSUME b) {
    if (VType(a) == VFloat) {
        SWAP(a, b);
    }
    union VDuration dur;
    dur.v = a;
    return ((union VDuration){
        .type = { .tag = VTPlain, .type = VDuration },
        .d = dur.d * b._float.f,
    }).v;
}

Value vDurationIntMul(Zone *z, Value CONSUME a, Value CONSUME b) {
    if (VType(a) == VInt) { 
        SWAP(a, b);
    }
    union VDuration dur;
    dur.v = a;
    return ((union VDuration){
        .type = { .tag = VTPlain, .type = VDuration },
        .d = dur.d * b._int.i,
    }).v;
}

Value vDurationDiv(Zone *z, Value CONSUME a, Value CONSUME b) {
    union VDuration da, db;
    da.v = a;
    db.v = b;
    return MkFloat((f64)da.d / (f64)db.d);
}

Value vDurationIDiv(Zone *z, Value CONSUME a, Value CONSUME b) {
    union VDuration da, db;
    da.v = a;
    db.v = b;
    return MkInt(da.d / db.d);
}

Value vDurationFloatDiv(Zone *z, Value CONSUME a, Value CONSUME b) {
    if (VType(a) == VFloat) {
        SWAP(a, b);
    }
    union VDuration dur;
    dur.v = a;
    return ((union VDuration){
        .type = { .tag = VTPlain, .type = VDuration },
        .d = dur.d / b._float.f,
    }).v;
}

Value vDurationIntDiv(Zone *z, Value CONSUME a, Value CONSUME b) {
    if (VType(a) == VInt) {
        SWAP(a, b);
    }
    union VDuration dur;
    dur.v = a;
    return ((union VDuration){
        .type = { .tag = VTPlain, .type = VDuration },
        .d = dur.d / b._int.i,
    }).v;
}
