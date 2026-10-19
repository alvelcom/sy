// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <ctype.h>

#include "core/defer.h"

#include "richtext/term_text.h"

static RichList newCollapserList(
    Collapsable *spec, TermBlockRenderer *one, TermBlockRenderer *multi
);
static Error endCollapserList(TermCollapser *c, TermBlockRenderer *parent);

/*
 * Line Renderer
 */

static Error lineText(void *self, TextStyle style, Str text) {
    TermLineRenderer *r = self;
    Writer w = r->writer;

    if (r->features->noEscapes) {
        return FPuts(text, w);
    }

    // we need to bring terminal state from a to b
    const TextStyle a = r->current;
    const TextStyle b = style;

    if (!ColorEq(a.color, b.color)) {
        Bytes seq = {};
        switch (b.color.tag) {
        default: NOT_IMPLEMENTED();
        case NoColor:      seq = B("\x1b[0m");  break;
        case BlackColor:   seq = B("\x1b[30m"); break; 
	    case MaroonColor:  seq = B("\x1b[31m"); break;  
	    case GreenColor:   seq = B("\x1b[32m"); break; 
	    case OliveColor:   seq = B("\x1b[33m"); break; 
	    case NavyColor:    seq = B("\x1b[34m"); break;
	    case PurpleColor:  seq = B("\x1b[35m"); break;  
	    case TealColor:    seq = B("\x1b[36m"); break;
	    case SilverColor:  seq = B("\x1b[37m"); break;  
	    case GreyColor:    seq = B("\x1b[90m"); break;
	    case RedColor:     seq = B("\x1b[91m"); break;
	    case LimeColor:    seq = B("\x1b[92m"); break;
	    case YellowColor:  seq = B("\x1b[93m"); break;  
	    case BlueColor:    seq = B("\x1b[94m"); break;
	    case FuchsiaColor: seq = B("\x1b[95m"); break;   
	    case AquaColor:    seq = B("\x1b[96m"); break;
	    case WhiteColor:   seq = B("\x1b[97m"); break;
        }
        TRY(FPut(seq, w));
        r->current.color = b.color;
    }
    if (a.bold != b.bold) {
        TRY(FPut(b.bold == True ? B("\e[1m") : B("\e[22m"), w));
        r->current.bold = b.bold;
    }
    if (a.italic != b.italic) {
        TRY(FPut(b.italic == True ? B("\e[3m") : B("\e[23m"), w));
        r->current.italic = b.italic;
    }
    if (a.underline != b.underline) {
        TRY(FPut(b.underline == True ? B("\e[4m") : B("\e[24m"), w));
        r->current.underline = b.underline;
    }

    return FPuts(text, w);
}

static Error lineLink(void *self, TextStyle style, Str url, Str text) {
    TermLineRenderer *r = self;

    if (r->features->noLinks) {
        NOT_IMPLEMENTED();
    } else {
        TRY(FPrint(r->writer, "\e]8;;", url, "\e"));
        style.underline = true;
        TRY(lineText(r, style, text));
        TRY(FPrint(r->writer, "\e]8;;\e"));
    }

    return NoError;
}

TYPE_INFO(TermLineRenderer);
IMPLEMENT_CUSTOM(RichText, TermLineRichText, TermLineRenderer)
    .selfTI = &TermLineRendererTI,
    .RichText = &TermLineRichText,

    .Text = lineText,
    .Link = lineLink,
END_IMPLEMENT

/*
 * Block Renderer
 */

static Error blockForceNewline(TermBlockRenderer *r) {
    r->newline = false;
    return lineText(r->line, NO_STYLE, SUBSLICE(spaces, 0, r->indent));
}

static Error blockInnerText(void *self, TextStyle style, Str text) {
    TermBlockRenderer *r = self;

    if (text.len == 0) {
        // just apply style
        return lineText(r->line, style, text);
    }

    while (text.len > 0) {
        if (r->newline) {
            TRY(blockForceNewline(r));
        }

        isize idx = StrIndexByte(text, '\n');
        if (idx == -1) {
            return lineText(r->line, style, text);
        }

        idx++;
        r->newline = true;
        TRY(lineText(r->line, style, SUBSLICE(text, 0, idx)));
        text = SUBSLICE(text, idx, text.len);
    }

    return NoError;
}

static Error blockText(void *self, TextStyle style, Str text) {
    TermBlockRenderer *r = self;
    return WrapText(&r->wrapper, style, text, blockInnerText, r);
}

static Error blockLink(void *self, TextStyle style, Str url, Str text) {
    TermBlockRenderer *r = self;
    return lineLink(r->line, style, url, text);
}

static RichBlock blockBlock(void *self, const Style style) {
    TermBlockRenderer *r = self;

    TermBlockRenderer *block = NEW(*block);

    i32 shift = 2;
    if (CAST(style, IndentStyle)) {
        shift = *CAST(style, IndentStyle);
    }
    *block = (TermBlockRenderer){
        .line = r->line,
        .wrapper = r->wrapper,
        .indent = r->indent + shift,
        .newline = r->newline,
    };
    block->wrapper.maxWidth = MAX(0, r->wrapper.maxWidth - shift);
    if (r->newline) {
        block->wrapper.left = block->wrapper.maxWidth;
    }

    return MkIface(TermBlockRichBlock, block);
}
static Error blockEndBlock(void *self, RichBlock blockIface) {
    TermBlockRenderer *r = self;
    TermBlockRenderer *child = MUST_CAST(blockIface, TermBlockRichBlock);

    r->newline = child->newline;
    WrapperMerge(&r->wrapper, &child->wrapper);

    free(child);
    return NoError;
}

static RichList blockList(void *self, const Style style) {
    TermBlockRenderer *r = self;

    Collapsable *collapsable = MUST_CAST(style, CollapsableStyle);
    return newCollapserList(collapsable, r, r);
}
static Error blockEndList(void *self, RichList list) {
    TermBlockRenderer *r = self;
    return endCollapserList(MUST_CAST(list, TermCollapserRichList), r);
}

TYPE_INFO(TermBlockRenderer);
IMPLEMENT_CUSTOM(RichText, TermBlockRichText, TermBlockRenderer)
    .selfTI = &TermBlockRendererTI,
    .RichText = &TermBlockRichText,

    .Text = blockText,
    .Link = blockLink,
END_IMPLEMENT
IMPLEMENT_CUSTOM(RichBlock, TermBlockRichBlock, TermBlockRenderer)
    .selfTI = &TermBlockRendererTI,
    .RichText = &TermBlockRichText,

    .Block = blockBlock,
    .EndBlock = blockEndBlock,

    .List = blockList,
    .EndList = blockEndList,
END_IMPLEMENT


/*
 * TermCollapser
 */

static Error collapserSwitchToMultiline(TermCollapser *c) {
    assert(!c->mustBeMultiLine);
    c->mustBeMultiLine = true;

    AccumulatorClean(&c->one.acc);
    return AccumulatorRedirect(&c->multi.acc, c->multi.output);
}

static Error collapserTextEx(
    TermCollapser *c, TextStyle style, Str textOne, Str textMulti
) {

    if (!c->mustBeMultiLine) {
        Error err = blockText(&c->one.block, style, textOne);
        if (ErrEq(err, ErrEnough)) {
            TRY(collapserSwitchToMultiline(c));
        } else if (err.tab) {
            return err;
        }
    }
    return blockText(&c->multi.block, style, textMulti);
}

static Error collapserText(void *self, TextStyle style, Str text) {
    return collapserTextEx(self, style, text, text);
}

static Error collapserLink(void *self, TextStyle style, Str url, Str text) {
    NOT_IMPLEMENTED();
}

static Error collapserItem(void *self, const Style style) {
    TermCollapser *c = self;

    if (c->items == 0) {
        PUSH(i32, c->multi.block.indent) -= 2;
        TRY(collapserTextEx(c, NO_STYLE, c->spec.one.open, c->spec.multi.open));
    } else {
        TRY(collapserTextEx(c, (TextStyle){ .sticky = True, .wrap = False }, c->spec.one.sep, c->spec.multi.sep));
    }

    c->items++;
    return NoError;
}

static Error collapserClose(TermCollapser *c) {
    if (c->items) {
        PUSH(i32, c->multi.block.indent) -= 2;
        TRY(collapserTextEx(
            c, NO_STYLE, c->spec.one.close, c->spec.multi.close
        ));
    } else {
        TRY(collapserText(c, NO_STYLE, c->spec.empty));
    }
        
    return NoError;
}

static RichList newCollapserList(
    Collapsable *spec, TermBlockRenderer *one, TermBlockRenderer *multi
) {
    TermCollapser *tc = NEW(*tc);
    *tc = (TermCollapser) {
        .spec = *spec
    };
    tc->one.line = *one->line;
    tc->one.line.writer = MkIface(AccumulatorWriter, &tc->one.acc);
    tc->one.output = one->line->writer;

    tc->multi.line = *multi->line;
    tc->multi.line.writer = MkIface(AccumulatorWriter, &tc->multi.acc);
    tc->multi.output = multi->line->writer;

    i32 left = MAX(one->wrapper.left, multi->wrapper.left);
    tc->one.block = (TermBlockRenderer) {
        .line = &tc->one.line,
        .wrapper = (Wrapper) {
            .oneliner = true,
            .maxWidth = left,
            .left = left,
        },
    };
    i32 shift = 2;
    tc->multi.block = (TermBlockRenderer) {
        .line = &tc->multi.line,
        .wrapper = (Wrapper) {
            .maxWidth = multi->wrapper.maxWidth - shift,
            .left = multi->wrapper.left,
        },
        .indent = multi->indent + shift,
        .newline = multi->newline,
    };
    
    return MkIface(TermCollapserRichList, tc);
}

static RichList collapserList(void *self, const Style style) {
    TermCollapser *c = self;
    return newCollapserList(
        MUST_CAST(style, CollapsableStyle), &c->one.block, &c->multi.block
    );
}

static Error endCollapserList(TermCollapser *c, TermBlockRenderer *parent) {
    defer {
        AccumulatorClean(&c->one.acc);
        AccumulatorClean(&c->multi.acc);
        free(c);
    }

    TRY(collapserClose(c));

    if (c->mustBeMultiLine) {
        TRY(ICALL(c->multi.line.writer, Flush));
        WrapperMerge(&parent->wrapper, &c->multi.block.wrapper);
    } else {
        TRY(AccumulatorRedirect(&c->one.acc, c->one.output));
        WrapperMerge(&parent->wrapper, &c->one.block.wrapper);
    }

    return NoError;
}

static Error collapserEndList(void *self, RichList listIface) {
    TermCollapser *c = self;
    TermCollapser *tc = MUST_CAST(listIface, TermCollapserRichList);

    defer {
        AccumulatorClean(&tc->one.acc);
        AccumulatorClean(&tc->multi.acc);
        free(tc);
    }

    TRY(collapserClose(tc));

    if (tc->mustBeMultiLine) {
        TRY(ICALL(tc->multi.line.writer, Flush));
        WrapperMerge(&c->multi.block.wrapper, &tc->multi.block.wrapper);
        c->multi.block.newline = tc->multi.block.newline;

        if (!c->mustBeMultiLine) {
            collapserSwitchToMultiline(c);
        }
    } else {
        if (c->multi.block.newline) {
            TRY(blockForceNewline(&c->multi.block));
        }
        TRY(ICALL(tc->multi.output, Write, tc->one.acc.buf));
        WrapperMerge(&c->multi.block.wrapper, &tc->one.block.wrapper);

        i32 width = WrapperWidth(&tc->one.block.wrapper);
        i32 left = c->one.block.wrapper.left - width;
        if (left > 0) {
            TRY(ICALL(tc->one.output, Write, tc->one.acc.buf));
            WrapperMerge(&c->one.block.wrapper, &tc->one.block.wrapper);
            c->one.block.wrapper.left = left;
        } else if (!c->mustBeMultiLine) {
            collapserSwitchToMultiline(c);
        }
    }

    return NoError;
}

TYPE_INFO(TermCollapser);
IMPLEMENT_CUSTOM(RichText, TermCollapserRichText, TermCollapser)
    .selfTI = &TermCollapserTI,
    .RichText = &TermCollapserRichText,

    .Text = collapserText,
    .Link = collapserLink,
END_IMPLEMENT
IMPLEMENT_CUSTOM(RichBlock, TermCollapserRichBlock, TermCollapser)
    .selfTI = &TermCollapserTI,
    .RichText = &TermCollapserRichText,

    .List = collapserList,
    .EndList = collapserEndList,
END_IMPLEMENT

IMPLEMENT_CUSTOM(RichList, TermCollapserRichList, TermCollapser)
    .selfTI = &TermCollapserTI,
    .RichText = &TermCollapserRichText,
    .RichBlock = &TermCollapserRichBlock,

    .Item = collapserItem,
END_IMPLEMENT
