// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <math.h>
#include <stdio.h>

#include "core/bufread.h"

#include "vm/command.h"
#include "vm/type_datetime_proto.h"
#include "vm/type_error.h"

static Error fromTime(void *self, VM *vm, i32 inLen) {
    TimeZone *tz = self;

    MemValue *m = &IDX(vm->argstack, 0);
    if (VType(m->v) == VTime) {
        return NoError;
    }
    if (!VIsStr(m->v)) {
        defer { VMArgsRestore(vm); }
        return MkVMError(vm, "string expected, can't convert ", VTypeName(m->v), " to time");
    }

    Value v = MTake(m);
    defer { VRelease(v); }

    char buf[128];
    Str tmp = VStrRef(&v);
    if (tmp.len + 1 >= sizeof(buf)) {
        defer { VMArgsRestore(vm); }
        return MkVMError(vm, "string is too long (", tmp.len, "), date time are expected to be smaller");
    }
    memcpy(buf, tmp.a, tmp.len);
    buf[tmp.len] = 0;

    i32 year = 0, month = 0, day = 0;

    char *s = buf;
    char *rest = NULL;
    defer { free(rest); }
    if (3 > sscanf(s, "%d-%d-%d%m[^^]", &year, &month, &day, &rest)) {
        defer { VMArgsRestore(vm); }
        return MkVMError(vm, "only YYYY-MM-DD date format is supported");
    }
    if (month > 12 || month < 1) {
        defer { VMArgsRestore(vm); }
        return MkVMError(vm, "bad month ", month, ", should be 1 to 12");
    }
    if (day > 31 || day < 1) {
        defer { VMArgsRestore(vm); }
        return MkVMError(vm, "bad day ", month, ", should be 1 to 31");
    }
    
    if (!rest) {
        m->v = MkTime(year, month-1, day, 0, 0, 0, 0, tz);
        return NoError;
    }

    char *time = rest;
    if (time[0] == ' ' || time[0] == 'T') {
        time++;
    } 

    i32 hour = 0, minute = 0;
    f64 second = 0;
    if (3 > sscanf(time, "%d:%d:%lf", &hour, &minute, &second)) {
        defer { VMArgsRestore(vm); }
        return MkVMError(vm, "only HH:MM:SS time format is supported");
    }
    if (hour < 0 || hour > 23) {
        defer { VMArgsRestore(vm); }
        return MkVMError(vm, "bad hour ", hour, ", should be 0 to 23");
    }
    if (minute < 0 || minute > 60) {
        defer { VMArgsRestore(vm); }
        return MkVMError(vm, "bad minute ", minute, ", should be 0 to 59");
    }
    if (second < 0 || second > 60) {
        defer { VMArgsRestore(vm); }
        return MkVMError(vm, "bad second ", second, ", should be 0 to 59");
    }

    i32 nanoseconds = fmod(second, 1.0) * 1e9;
    Value out = MkTime(year, month-1, day, hour, minute, (i32)second, nanoseconds, tz);
    Error err = AS(out, Error);
    if (err.tab) {
        VMArgsRestore(vm);
        return err;
    }
    m->v = out;
    return NoError;
}

static Error toTime(void *self, VM *vm, i32 inLen) {
    TimeZone *tz = self;
    MemValue *m = &IDX(vm->argstack, 0);
    Bytes out = ZBytes(vm->zone, 0);
    VTimeWrite(m->v, tz, MkIface(BytesWriter, &out));
    MSet(m, MkStrFromBytes(out));
    return NoError;
}

IMPLEMENT_CUSTOM(Cmd, FromSingleTimeCmd, TimeZone)
    .RunStack = fromTime,
END_IMPLEMENT
IMPLEMENT_CUSTOM(Cmd, ToSingleTimeCmd, TimeZone)
    .RunStack = toTime,
END_IMPLEMENT
IMPLEMENT_CUSTOM(FmtCmd, TimeFmtCmd, TimeZone)
    .From = fromTime,
    .To = toTime,
END_IMPLEMENT
