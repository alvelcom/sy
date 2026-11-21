// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/prelude.h"

typedef struct {
    const Str name;
    const Str version;
    const Str copyright;
    const Str license;
} ComponentInfo;

DEFINE_SLICE(ComponentInfo, ComponentsInfo);

#define BSD2    S("BSD-2-Clause")
#define Apache2 S("Apache-2.0")
#define LGPL    S("LGPL-3.0-or-later")

// Must be defined in the command
extern const ComponentInfo  ProgramInfo;
extern const ComponentsInfo DepsInfo;
extern const Str BuildDate;
extern const Str BuildVersion;
