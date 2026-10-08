// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"

#include "richtext/rich.h"

TYPE_INFO_IFACE(RichBlock);
TYPE_INFO_IFACE(RichText);
TYPE_INFO_IFACE(RichTable);
TYPE_INFO_IFACE(RichList);
TYPE_INFO_IFACE(RichDoc);
TYPE_INFO_IFACE(Style);

TYPE_INFO_FIELDS(Collapsable)
    TIFIELD(Collapsable, one.open,  &StrTI),
    TIFIELD(Collapsable, one.close, &StrTI),
    TIFIELD(Collapsable, multi.open,  &StrTI),
    TIFIELD(Collapsable, multi.close, &StrTI),
END_TYPE_INFO_FIELDS

