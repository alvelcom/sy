// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "ast.h"

#include "core/fmt.h"

void NodeFormat(Node node, struct Format fmt, Writer w);

IMPLEMENT_PROTO(Formatter, NodeFormatter, Node);

void NodeRangePrinter(Node node, Writer w);
