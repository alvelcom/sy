// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "builtin/builtin.h"

extern OptMapper JobsRunOpts;

static const CmdName subcommands[] = {
    { S("run"), MkIface(OptMapperCmd, &JobsRunOpts) },
};
CmdRouter JobsRouter = MK_CMD_ROUTER("jobs", "run parallel tasks", subcommands, {});
