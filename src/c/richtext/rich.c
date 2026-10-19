// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/ansiterm.h"
#include "core/defer.h"
#include "core/reflection.h"

#include "richtext/rich.h"
#include "richtext/term_text.h"

IMPLEMENT(Style, Collapsable)
END_IMPLEMENT

IMPLEMENT_CUSTOM(Style, IndentStyle, i32)
    .selfTI = &i32TI,
END_IMPLEMENT

TYPE_INFO(TextStyle);

const Collapsable MapCollapsable = {
    .one   = { S("{ "),   S(" }"),   S(", ") },
    .multi = { S("{\n"),  S("\n}"),  S(",\n")  },
    .empty = S("{}"),
};
const Collapsable ListCollapsable = {
    .one   = { S("["),   S("]"),   S(", ") },
    .multi = { S("[\n"), S("\n]"), S(",\n")  },
    .empty = S("[]"),
};
const Collapsable CallCollapsable = {
    .one   = { S("("), S(")"), S(" ") },
    .multi = { S("("), S(")"), S("\n")  },
    .empty = S("()"),
};

bool RichBlockSupports(Writer w) {
    struct BufferedWriter *bw = CAST(w, BufferedWriter);
    if (!bw) {
        bw = CAST(w, LineBufferedWriter);
    }
    if (!bw) {
        return false;
    }
    ANSITerm *t = CAST(bw->w, ANSITermOutWriter);
    if (!t) {
        t = CAST(bw->w, ANSITermErrWriter);
    }
    return t != NULL;
}

RichBlock NewRichBlock(Writer w) {
    struct {
        TermBlockRenderer block;
        TermFeatures features;
        TermLineRenderer line;
    } *obj = NEW(*obj);
    obj->features = (TermFeatures) {};
    obj->line = (TermLineRenderer) {
        .features = &obj->features,
        .writer = w,
    };
    obj->block = (TermBlockRenderer) {
        .line = &obj->line,
        .newline = true,
    };
    RichBlock block = MkIface(TermBlockRichBlock, &obj->block);

    struct BufferedWriter *bw = CAST(w, BufferedWriter);
    if (!bw) {
        bw = CAST(w, LineBufferedWriter);
    }
    if (bw) {
        ANSITerm *t = CAST(bw->w, ANSITermOutWriter);
        if (!t) {
            t = CAST(bw->w, ANSITermErrWriter);
        }
        if (t) {
            obj->features.size = ANSITermSize(t);
            obj->block.wrapper.maxWidth = obj->features.size.x;
            obj->block.wrapper.left = obj->features.size.x;
            return block;
        }
    }

    // fallback
    obj->block.wrapper.maxWidth = 100;
    obj->block.wrapper.left = 100;
    obj->features.noEscapes = true;
    return block;
}

Error EndRichBlock(Writer w, RichBlock rich) {
    TermBlockRenderer *block = MUST_CAST(rich, TermBlockRichBlock);
    free(block);
    return NoError;
}

