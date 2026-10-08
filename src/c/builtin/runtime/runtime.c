// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"

#include "builtin/builtin.h"

IMPLEMENT_PROTO(Cmd, RuntimeDumpCmd, Empty);
IMPLEMENT_PROTO(Cmd, RuntimeRCCmd, Empty);

static const CmdName subcommands[] = {
    { S("dump"), MkIface(RuntimeDumpCmd, EMPTY) },
    { S("rc"),   MkIface(RuntimeRCCmd, EMPTY) },
};

CmdRouter RuntimeRouter = MK_CMD_ROUTER(
    "runtime", "sy's debug and tuning", subcommands, {}
);
