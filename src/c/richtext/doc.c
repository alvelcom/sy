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

/*
 * Doc Error
 */
static void docError(void *self, Writer w) {
    struct DocError *err = self;
    ICALL(err->err, Error, w);
}

static bool docIs(Error self, Error theOther) {
    struct DocError *err = self.self;
    return ErrEq(err->err, theOther);
}

static Error docUnwrap(void *self) {
    struct DocError *err = self;
    return err->err;
}

static void docFree(void *self) {
    struct DocError *err = self;
    FREE(err->err);
    FreeArena(err->arena);
}

Error ErrorAttachDoc(Error err, Doc doc, Freer freer) {
    Arena *a = ArenaFromFreer(freer);
    ARENA_NEW(a, struct DocError, out) {
        .err = err,
        .doc = doc,
        .arena = a,
    };
    return MkIface(DocError, out);
}

IMPLEMENT_CUSTOM(Error, DocError, struct DocError)
    .Error  = docError,
    .Is     = docIs,
    .Unwrap = docUnwrap,
    .Free   = docFree,
END_IMPLEMENT

Error ErrorRichDisplay(Error err, RichBlock b) {
    assert(err.tab != NULL);

    struct DocError *docErr = CAST(err, DocError);
    while (docErr == NULL && err.tab->Unwrap) {
        err = ICALL(err, Unwrap);
        assert(err.tab != NULL);
        docErr = CAST(err, DocError);
    }
    if (docErr != NULL) {
        TRY(ErrorRichDisplay(docErr->err, b));
        return ICALL(docErr->doc, Dump, b);
    }

    TRY(RichPrint(b, BOLD, ErrorKind(err), ": "));
    Bytes buf = {};
    defer { free(buf.a); }
    ICALL(err, Error, MkIface(BytesWriter, &buf));
    APPEND(buf, '\n');
    return RichPrint(b, BytesToStr(buf));
}
