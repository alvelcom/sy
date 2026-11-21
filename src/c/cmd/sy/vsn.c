// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/vsn.h"

const Str BuildDate = S(BUILD_DATE);
const Str BuildVersion = S(BUILD_VERSION);

const ComponentInfo ProgramInfo = {
    .name = S("sy"),
    .version = S(BUILD_VERSION),
    .copyright = S("2024-2026 Pavel Khusainov"),
    .license = LGPL,
};

static const ComponentInfo deps[] = {
    {
        .name = S("nsync"),
        .version = S("1.30.0"),
        .copyright = S("2016 Google Inc."),
        .license = Apache2,
    }, {
        .name = S("xxhash"),
        .version = S(""),
        .copyright = S("2012-2023 Yann Collet"),
        .license = BSD2,
    }, {
        .name = S("bestline"),
        .version = S(""),
        .copyright = S("2018-2021 Justine Tunney, 2010-2016 Salvatore Sanfilippo, 2010-2013 Pieter Noordhuis"),
        .license = BSD2,
    },
};

const ComponentsInfo DepsInfo = { (ComponentInfo *)deps, ARRAY_LEN(deps) };
