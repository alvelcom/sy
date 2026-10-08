// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "builtin/builtin.h"

extern OptMapper StrJoinOpts, StrSplitOpts;
extern OptMapper StrHasPrefixOpts, StrHasSuffixOpts, StrReplaceOpts;

static const CmdName subcommands[] = {
    { S("join") ,      MkIface(OptMapperCmd, &StrJoinOpts) },
    { S("has-prefix"), MkIface(OptMapperCmd, &StrHasPrefixOpts) },
    { S("has-suffix"), MkIface(OptMapperCmd, &StrHasSuffixOpts) },
    { S("replace"),    MkIface(OptMapperCmd, &StrReplaceOpts) },
    { S("split"),      MkIface(OptMapperCmd, &StrSplitOpts) },
};

CmdRouter StrRouter = MK_CMD_ROUTER(
    "str", "string manipulation functions", subcommands, {}
);
