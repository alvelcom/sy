// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "vm/command.h"

const Str colonStr = S(":");
const Str commaStr = S(",");
const Str dashStr  = S("-");
const Str dotStr   = S(".");
const Str newlineStr = S("\n");
const Str semicolonStr = S(";");
const Str slashStr = S("/");
const Str spaceStr = S(" ");
const Str tabStr   = S("\t");
const Str underscoreStr = S("_");

const duration dayDur = 24 * Hour;
const duration hourDur = Hour;
const duration minuteDur = Minute;
const duration secondDur = Second;
const duration millisecondDur = Millisecond;
const duration microsecondDur = Microsecond;
const duration nanosecondDur = Nanosecond;

/*
 * from single
 */
IMPLEMENT_PROTO(Cmd, FromSingleBoolCmd,    Empty);
IMPLEMENT_PROTO(Cmd, FromSingleCSVCmd,     Empty);
IMPLEMENT_PROTO(Cmd, FromSingleColumnsCmd, Empty);
IMPLEMENT_PROTO(Cmd, FromSingleFloatCmd,   Empty);
IMPLEMENT_PROTO(Cmd, FromSingleIPCmd,      Empty);
IMPLEMENT_PROTO(Cmd, FromSingleIPNetCmd,   Empty);
IMPLEMENT_PROTO(Cmd, FromSingleIntCmd,     Empty);
IMPLEMENT_PROTO(Cmd, FromSingleJSONCmd,    Empty);
IMPLEMENT_PROTO(Cmd, FromSingleRunesCmd,   Empty);
IMPLEMENT_PROTO(Cmd, FromSingleSemVerCmd,  Empty);
IMPLEMENT_PROTO(Cmd, FromSingleShLexCmd,   Empty);
IMPLEMENT_PROTO(Cmd, FromSingleStrCmd,     Empty);
IMPLEMENT_PROTO(Cmd, FromSingleTimeCmd,    TimeZone);

IMPLEMENT_PROTO(Cmd, FromSingleDurationCmd, Empty);
IMPLEMENT_PROTO(Cmd, FromSingleDurationUnitCmd, duration);

IMPLEMENT_PROTO(Cmd, FromSingleSplitterCmd, Str);

static const CmdName fromSingle[] = {
    { S("bool"),  MkIfaceUnqual(FromSingleBoolCmd,  EMPTY) },
    { S("csv"),   MkIfaceUnqual(FromSingleCSVCmd,   EMPTY) },
    { S("float"), MkIfaceUnqual(FromSingleFloatCmd, EMPTY) },
    { S("int"),   MkIfaceUnqual(FromSingleIntCmd,   EMPTY) },
    { S("ip"),    MkIfaceUnqual(FromSingleIPCmd,    EMPTY) },
    { S("ipnet"), MkIfaceUnqual(FromSingleIPNetCmd, EMPTY) },
    { S("json"),  MkIfaceUnqual(FromSingleJSONCmd,  EMPTY) },
    { S("runes"), MkIfaceUnqual(FromSingleRunesCmd, EMPTY) },
    { S("semver"),MkIfaceUnqual(FromSingleSemVerCmd,EMPTY) },
    { S("shlex"), MkIfaceUnqual(FromSingleShLexCmd, EMPTY) },
    { S("str"),   MkIfaceUnqual(FromSingleStrCmd,   EMPTY) },

    { S("time"),  MkIface(FromSingleTimeCmd, (TimeZone *)NULL) },
    { S("local"), MkIfaceUnqual(FromSingleTimeCmd, &LocalTimeZone) },
    { S("utc"),   MkIfaceUnqual(FromSingleTimeCmd, &UTCTimeZone) },

    { S("duration"),     MkIface(FromSingleDurationCmd, EMPTY) },
    { S("days"),         MkIfaceUnqual(FromSingleDurationUnitCmd,  &dayDur) },
    { S("hours"),        MkIfaceUnqual(FromSingleDurationUnitCmd,  &hourDur) },
    { S("minutes"),      MkIfaceUnqual(FromSingleDurationUnitCmd,  &minuteDur) },
    { S("s"),            MkIfaceUnqual(FromSingleDurationUnitCmd,  &secondDur) },
    { S("seconds"),      MkIfaceUnqual(FromSingleDurationUnitCmd,  &secondDur) },
    { S("ms"),           MkIfaceUnqual(FromSingleDurationUnitCmd,  &millisecondDur) },
    { S("milliseconds"), MkIfaceUnqual(FromSingleDurationUnitCmd,  &millisecondDur) },
    { S("us"),           MkIfaceUnqual(FromSingleDurationUnitCmd,  &microsecondDur) },
    { S("µs"),           MkIfaceUnqual(FromSingleDurationUnitCmd,  &microsecondDur) },
    { S("microseconds"), MkIfaceUnqual(FromSingleDurationUnitCmd,  &microsecondDur) },
    { S("ns"),           MkIfaceUnqual(FromSingleDurationUnitCmd,  &nanosecondDur) },
    { S("nanoseconds"),  MkIfaceUnqual(FromSingleDurationUnitCmd,  &nanosecondDur) },

    { S("colons"),  MkIfaceUnqual(FromSingleSplitterCmd, &colonStr) },
    { S("columns"), MkIfaceUnqual(FromSingleColumnsCmd,  EMPTY) },
    { S("commas"),  MkIfaceUnqual(FromSingleSplitterCmd, &commaStr) },
    { S("dashes"),  MkIfaceUnqual(FromSingleSplitterCmd, &dashStr)  },
    { S("dots"),    MkIfaceUnqual(FromSingleSplitterCmd, &dotStr)   },
    { S("lines"),   MkIfaceUnqual(FromSingleSplitterCmd, &newlineStr) },
    { S("semicolons"), MkIfaceUnqual(FromSingleSplitterCmd, &semicolonStr) },
    { S("slashes"), MkIfaceUnqual(FromSingleSplitterCmd, &slashStr) },
    { S("spaces"),  MkIfaceUnqual(FromSingleSplitterCmd, &spaceStr) },
    { S("tabs"),    MkIfaceUnqual(FromSingleSplitterCmd, &tabStr) },
    { S("underscores"), MkIfaceUnqual(FromSingleSplitterCmd, &underscoreStr) },
};

CmdRouter fromSingleRouter = MK_CMD_ROUTER("from single", ": formatters", fromSingle, {});

/*
 * from
 */
IMPLEMENT_PROTO(Cmd, FromCSVCmd, Empty);
IMPLEMENT_PROTO(Cmd, FromColumnsCmd, Empty);
IMPLEMENT_PROTO(Cmd, FromJSONCmd, Empty);
IMPLEMENT_PROTO(Cmd, FromListCmd, Empty);
IMPLEMENT_PROTO(Cmd, FromTextCmd, Empty);
IMPLEMENT_PROTO(Cmd, FromTxTarCmd, Empty);

static const CmdName from[] = {
    { S("columns"), MkIface(FromColumnsCmd, EMPTY) },
    { S("csv"),     MkIface(FromCSVCmd,     EMPTY) },
    { S("json"),    MkIface(FromJSONCmd,    EMPTY) },
    { S("list"),    MkIface(FromListCmd,    EMPTY) },
    { S("single"),  MkIface(CmdRouterCmd,   &fromSingleRouter), .skip = true },
    { S("text"),    MkIface(FromTextCmd,    EMPTY) },
    { S("txtar"),   MkIface(FromTxTarCmd,   EMPTY) },
};
CmdRouter FromRouter = MK_CMD_ROUTER("from", "convert from a type", from, {});

/*
 * to single
 */
IMPLEMENT_PROTO(Cmd, ToSingleBoolCmd,   Empty);
IMPLEMENT_PROTO(Cmd, ToSingleCSVCmd,    Empty);
IMPLEMENT_PROTO(Cmd, ToSingleFloatCmd,  Empty);
IMPLEMENT_PROTO(Cmd, ToSingleIPCmd,     Empty);
IMPLEMENT_PROTO(Cmd, ToSingleIPNetCmd,  Empty);
IMPLEMENT_PROTO(Cmd, ToSingleIntCmd,    Empty);
IMPLEMENT_PROTO(Cmd, ToSingleJSONCmd,   Empty);
IMPLEMENT_PROTO(Cmd, ToSingleRunesCmd,  Empty);
IMPLEMENT_PROTO(Cmd, ToSingleSemVerCmd, Empty);
IMPLEMENT_PROTO(Cmd, ToSingleShLexCmd,  Empty);
IMPLEMENT_PROTO(Cmd, ToSingleStrCmd,    Empty);
IMPLEMENT_PROTO(Cmd, ToSingleTimeCmd,   TimeZone);

IMPLEMENT_PROTO(Cmd, ToSingleDurationCmd, Empty);
IMPLEMENT_PROTO(Cmd, ToSingleDurationUnitCmd, duration);

IMPLEMENT_PROTO(Cmd, ToSingleSplitterCmd, Str);

static const CmdName toSingle[] = {
    { S("bool"),  MkIface(ToSingleBoolCmd,  EMPTY) },
    { S("csv"),   MkIface(ToSingleCSVCmd,   EMPTY) },
    { S("float"), MkIface(ToSingleFloatCmd, EMPTY) },
    { S("int"),   MkIface(ToSingleIntCmd,   EMPTY) },
    { S("ip"),    MkIface(ToSingleIPCmd,    EMPTY) },
    { S("ipnet"), MkIface(ToSingleIPNetCmd, EMPTY) },
    { S("json"),  MkIface(ToSingleJSONCmd,  EMPTY) },
    { S("runes"), MkIface(ToSingleRunesCmd, EMPTY) },
    { S("semver"),MkIface(ToSingleSemVerCmd,EMPTY) },
    { S("shlex"), MkIface(ToSingleShLexCmd, EMPTY) },
    { S("str"),   MkIface(ToSingleStrCmd,   EMPTY) },

    { S("time"),  MkIface(ToSingleTimeCmd, (TimeZone *)NULL) },
    { S("local"), MkIfaceUnqual(ToSingleTimeCmd, &LocalTimeZone) },
    { S("utc"),   MkIfaceUnqual(ToSingleTimeCmd, &UTCTimeZone) },

    { S("duration"),     MkIfaceUnqual(ToSingleDurationCmd, EMPTY) },
    { S("days"),         MkIfaceUnqual(ToSingleDurationUnitCmd,  &dayDur) },
    { S("hours"),        MkIfaceUnqual(ToSingleDurationUnitCmd,  &hourDur) },
    { S("minutes"),      MkIfaceUnqual(ToSingleDurationUnitCmd,  &minuteDur) },
    { S("s"),            MkIfaceUnqual(ToSingleDurationUnitCmd,  &secondDur) },
    { S("seconds"),      MkIfaceUnqual(ToSingleDurationUnitCmd,  &secondDur) },
    { S("ms"),           MkIfaceUnqual(ToSingleDurationUnitCmd,  &millisecondDur) },
    { S("milliseconds"), MkIfaceUnqual(ToSingleDurationUnitCmd,  &millisecondDur) },
    { S("us"),           MkIfaceUnqual(ToSingleDurationUnitCmd,  &microsecondDur) },
    { S("µs"),           MkIfaceUnqual(ToSingleDurationUnitCmd,  &microsecondDur) },
    { S("microseconds"), MkIfaceUnqual(ToSingleDurationUnitCmd,  &microsecondDur) },
    { S("ns"),           MkIfaceUnqual(ToSingleDurationUnitCmd,  &nanosecondDur) },
    { S("nanoseconds"),  MkIfaceUnqual(ToSingleDurationUnitCmd,  &nanosecondDur) },

    { S("colons"),  MkIfaceUnqual(ToSingleSplitterCmd, &colonStr) },
    { S("columns"), MkIfaceUnqual(ToSingleSplitterCmd, &spaceStr) },
    { S("commas"),  MkIfaceUnqual(ToSingleSplitterCmd, &commaStr) },
    { S("dashes"),  MkIfaceUnqual(ToSingleSplitterCmd, &dashStr)  },
    { S("dots"),    MkIfaceUnqual(ToSingleSplitterCmd, &dotStr)   },
    { S("lines"),   MkIfaceUnqual(ToSingleSplitterCmd, &newlineStr) },
    { S("semicolons"), MkIfaceUnqual(ToSingleSplitterCmd, &semicolonStr) },
    { S("slashes"), MkIfaceUnqual(ToSingleSplitterCmd, &slashStr) },
    { S("spaces"),  MkIfaceUnqual(ToSingleSplitterCmd, &spaceStr) },
    { S("underscores"), MkIfaceUnqual(ToSingleSplitterCmd, &underscoreStr) },
    { S("tabs"),    MkIfaceUnqual(ToSingleSplitterCmd, &tabStr) },
};

CmdRouter toSingleRouter = MK_CMD_ROUTER("to single", "@ formatters", toSingle, {});

/*
 * to
 */
IMPLEMENT_PROTO(Cmd, ToColumnsCmd, Empty);
IMPLEMENT_PROTO(Cmd, ToCSVCmd, Empty);
IMPLEMENT_PROTO(Cmd, ToJSONCmd, Empty);
IMPLEMENT_PROTO(Cmd, ToListCmd, Empty);
IMPLEMENT_PROTO(Cmd, ToTextCmd, Empty);
IMPLEMENT_PROTO(Cmd, ToTxTarCmd, Empty);

static const CmdName to[] = {
    { S("columns"), MkIface(ToColumnsCmd, EMPTY) },
    { S("csv"),     MkIface(ToCSVCmd,     EMPTY) },
    { S("json"),    MkIface(ToJSONCmd,    EMPTY) },
    { S("list"),    MkIface(ToListCmd,    EMPTY) },
    { S("single"),  MkIface(CmdRouterCmd, &toSingleRouter), .skip = true },
    { S("text"),    MkIface(ToTextCmd,    EMPTY) },
    { S("txtar"),   MkIface(ToTxTarCmd,   EMPTY) },
};
CmdRouter ToRouter = MK_CMD_ROUTER("to", "convert to a type", to, {});
