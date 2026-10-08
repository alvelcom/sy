// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"
#include "core/vsn.h"

TYPE_INFO_FIELDS(ComponentInfo)
    TIFIELD(ComponentInfo, name, &StrTI),
    TIFIELD(ComponentInfo, version, &StrTI),
    TIFIELD(ComponentInfo, copyright, &StrTI),
    TIFIELD(ComponentInfo, license, &StrTI),
END_TYPE_INFO_FIELDS

TYPE_INFO_SLICE(ComponentInfo, ComponentsInfo);

