// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "vm/command.h"

extern const Str colonStr, commaStr, dashStr, dotStr,
    newlineStr, semicolonStr, slashStr, spaceStr, tabStr;

IMPLEMENT_PROTO(FmtCmd, BoolFmtCmd,  Empty);
IMPLEMENT_PROTO(FmtCmd, CSVFmtCmd,   Empty);
IMPLEMENT_PROTO(FmtCmd, FloatFmtCmd, Empty);
IMPLEMENT_PROTO(FmtCmd, IntFmtCmd,   Empty);
IMPLEMENT_PROTO(FmtCmd, JSONFmtCmd,  Empty);
IMPLEMENT_PROTO(FmtCmd, RunesFmtCmd, Empty);
IMPLEMENT_PROTO(FmtCmd, StrFmtCmd,   Empty);
IMPLEMENT_PROTO(FmtCmd, TimeFmtCmd,  TimeZone);

IMPLEMENT_PROTO(FmtCmd, SplitterFmtCmd, Str);

#define BOOL_FMT MkIface(BoolFmtCmd, EMPTY)
#define INT_FMT  MkIface(IntFmtCmd,  EMPTY)
#define STR_FMT  MkIface(StrFmtCmd,  EMPTY)
#define TIME_FMT MkIface(TimeFmtCmd, (TimeZone *)NULL)

