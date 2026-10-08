// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/bufread.h"

#include "vm/command.h"
#include "vm/type_datetime_proto.h"
#include "vm/type_error.h"

#include "builtin/formatters.h"

static Error fromUnit(void *self, VM *vm, i32 inLen) {
    duration unit = *(duration *)self;

    MemValue *m = &IDX(vm->argstack, 0);
    if (VIsStr(m->v)) {
        TRY(FloatFmtCmd.From(NULL, vm, inLen));
    }

    Value v = MTake(m);
    switch (VType(v)) {
    case VInt: {
        m->v = MkDuration(v._int.i * unit);
        return NoError;
    }
    case VFloat: {
        m->v = MkDuration(v._float.f * unit);
        return NoError;
    }
    case VDuration: {
        m->v = v;
        return NoError;
    }
    default: {
        VMArgsRestore(vm);
        defer { VRelease(v); }
        return MkVMError(vm, "can't convert ", VTypeName(v), " to duration");
    }
    }
}

static Error toUnit(void *self, VM *vm, i32 inLen) {
    duration unit = *(duration *)self;

    MemValue *m = &IDX(vm->argstack, 0);
    Value v = MTake(m);
    if (VType(v) != VDuration) {
        VMArgsRestore(vm);
        defer { VRelease(v); }
        return MkVMError(vm, VTypeName(v), " is not a duration");
    }
    f64 num = VDurationDuration(v);
    num /= unit;
    m->v = MkFloat(num);
    return NoError;
}

static Error fromDuration(void *self, VM *vm, i32 inLen) {
    MemValue *m = &IDX(vm->argstack, 0);
    if (VType(m->v) == VDuration) {
        return NoError;
    }
    Value v = m->v;
    defer { VRelease(v); }
    if (!VIsStr(m->v)) {
        defer { VMArgsRestore(vm); }
        return MkVMError(vm, VTypeName(v), " can't be converted to a duration");
    }
    
    struct StrReader sr = { VStrRef(&v) };
    Reader r = MkIface(StrReader, &sr);

    duration out = 0;
    while (r.self->len > 0) {
        Error err = {};
        f64 num = ParseF64(r, &err);
        if (err.tab) {
            return MkVMError(
                vm, "can't parse ",
                F(.verb='q'), VStrRef(&v),
                " as duration: ", err
            );
        }
        Str unit = BytesToStr(*r.self);
        if (unit.len == 0) {
            return MkVMError(vm, "no duration unit");
        }

        if (StrHasPrefix(unit, S("s"))) {
            out += num * Second;
            READER_ADVANCE(r, 1);
        } else if (StrHasPrefix(unit, S("ms"))) {
            out += num * Millisecond;
            READER_ADVANCE(r, 2);
        } else if (StrHasPrefix(unit, S("us"))) {
            out += num * Microsecond;
            READER_ADVANCE(r, 2);
        } else if (StrHasPrefix(unit, S("µs"))) {
            out += num * Microsecond;
            READER_ADVANCE(r, S("µs").len);
        } else if (StrHasPrefix(unit, S("ns"))) {
            out += num;
            READER_ADVANCE(r, 2);
        } else if (StrHasPrefix(unit, S("m"))) {
            out += num * Minute;
            READER_ADVANCE(r, 1);
        } else if (StrHasPrefix(unit, S("h"))) {
            out += num * Hour;
            READER_ADVANCE(r, 1);
        } else {
            defer { VMArgsRestore(vm); }
            return MkVMError(vm, "unknown unit: ", F(.verb='q'), unit);
        }
    }

    m->v = MkDuration(out);
    return NoError;
}

static Error toDuration(void *self, VM *vm, i32 inLen) {
    MemValue *m = &IDX(vm->argstack, 0);
    Value v = MTake(m);
    if (VType(v) != VDuration) {
        VMArgsRestore(vm);
        defer { VRelease(v); }
        return MkVMError(vm, VTypeName(v), " is not a duration");
    }

    Bytes out = ZBytes(vm->zone, 16);
    Error err = durationWrite(v, MkIface(BytesWriter, &out));
    if (err.tab) {
        free(out.a);
        return err;
    }
    m->v = MkStrFromBytes(out);
    return NoError;
}

IMPLEMENT_CUSTOM(Cmd, FromSingleDurationUnitCmd, duration)
    .RunStack = fromUnit,
END_IMPLEMENT
IMPLEMENT_CUSTOM(Cmd, ToSingleDurationUnitCmd, duration)
    .RunStack = toUnit,
END_IMPLEMENT
IMPLEMENT_CUSTOM(FmtCmd, DurationUnitFmtCmd, duration)
    .From = fromUnit,
    .To = toUnit,
END_IMPLEMENT

IMPLEMENT_CUSTOM(Cmd, FromSingleDurationCmd, Empty)
    .RunStack = fromDuration,
END_IMPLEMENT
IMPLEMENT_CUSTOM(Cmd, ToSingleDurationCmd, Empty)
    .RunStack = toDuration,
END_IMPLEMENT
IMPLEMENT_CUSTOM(FmtCmd, DurationFmtCmd, Empty)
    .From = fromDuration,
    .To = toDuration,
END_IMPLEMENT
