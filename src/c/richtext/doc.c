// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"

#include "richtext/doc.h"

TYPE_INFO_IFACE(Doc);

static Error strDump(void *self, RichBlock b) {
    Str *s = self;
    return ICALL(b, RichText->Text, NO_STYLE, *s);
}
IMPLEMENT(Doc, Str)
    .Dump = strDump
END_IMPLEMENT

static Error multiDump(void *self, RichBlock b) {
    Docs *docs = self;
    for (i32 i = 0; i < docs->len; i++) {
        TRY(ICALL(docs->a[i], Dump, b));
    }
    return NoError;
}
IMPLEMENT_CUSTOM(Doc, MultiDoc, Docs)
    .Dump = multiDump,
END_IMPLEMENT

Error DumpInRichBlock(RichBlock b, Style s, Doc doc) {
    RichBlock sub = ICALL(b, Block, s);
    return JOIN_ERRORS(
        ICALL(doc, Dump, sub),
        ICALL(b, EndBlock, sub)
    );
}
