// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "ast/ast.h"
#include "richtext/doc.h"

typedef struct FuncHelp {
    Str       name;
    NodeFunc *func;
} FuncHelp;
TYPE_INFO_PROTO(FuncHelp);

IMPLEMENT_PROTO(Doc, FuncSynopsisDoc, FuncHelp);
IMPLEMENT_PROTO(Doc, FuncDescriptionDoc, FuncHelp);
IMPLEMENT_PROTO(Doc, FuncOptionsDoc, FuncHelp);
IMPLEMENT_PROTO(Doc, NodeFileDescriptionDoc, NodeFile);

Str CommentSummary(CommentGroup *group);
