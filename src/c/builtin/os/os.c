// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "builtin/builtin.h"

extern OptMapper OSStatOpts;

static const CmdName osSubcommands[] = {
    { S("stat"),  MkIface(OptMapperCmd, &OSStatOpts) },
};
CmdRouter OSRouter = MK_CMD_ROUTER("os", "system functions", osSubcommands, {});
