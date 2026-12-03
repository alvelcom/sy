// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "richtext/rich.h"

// Doc can be used to represent a rich document. The only thing, that
// a document can do, is to dump itself into a RichBlock.
INTERFACE(Doc)
    Error (*Dump)(void *self, RichBlock b);
END_INTERFACE

DEFINE_SLICE(Doc, Docs);

IMPLEMENT_PROTO(Doc, StrDoc, Str);
IMPLEMENT_PROTO(Doc, MultiDoc, Docs);

Error DumpInRichBlock(RichBlock b, Style s, Doc doc);

struct DocError {
    Error  err;
    Doc    doc;
    Arena *arena;
};

Error ErrorAttachDoc(Error err, Doc doc, Freer freer);
IMPLEMENT_PROTO(Error, DocError, struct DocError);
Error ErrorRichDisplay(Error err, RichBlock b);

