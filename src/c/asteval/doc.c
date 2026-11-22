// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/bytes.h"
#include "core/unicode.h"

#include "asteval/doc.h"

static i32 findParEnd(Strs lines, i32 begin) {
    i32 j = begin + 1;
    for (; j < lines.len; j++) {
        if (StrTrimSpaces(lines.a[j]).len == 0) {
            break;
        }
    }
    return j;
}

Error dumpComment(Strs lines, RichBlock b) {
    bool addNewline = false;
    for (i32 i = 0; i < lines.len; ) {
        if (StrTrimSpaces(lines.a[i]).len == 0) {
            i++;
            continue;
        }

        i32 j = findParEnd(lines, i);
        if (addNewline) {
            TRY(ICALL(b, RichText->Text, NO_STYLE, S("\n")));
        }
        addNewline = true;
        for (; i < j; i++) {
            TRY(ICALL(b, RichText->Text, NO_STYLE, StrTrimSpaces(lines.a[i])));
            if (i + 1 < j) {
                TRY(ICALL(b, RichText->Text, NO_STYLE, S(" ")));
            }
        }
        TRY(ICALL(b, RichText->Text, NO_STYLE, S("\n")));
    }

    return NoError;
}

static Str argType(NodeExpr expr) {
    if (expr.type == NExpand) {
        expr = expr.expand->expr;
    }
    if (expr.type == NConvert) {
        return expr.convert->fmt;
    }
    return EmptyStr;
}

static Str argTypeNoBool(NodeExpr expr) {
    Str type = argType(expr);
    return StrEqual(type, S("bool")) ? EmptyStr : type;
}

static Str argName(NodeExpr expr) {
    Str fallback = S("arg");
    if (expr.type == NExpand) {
        expr = expr.expand->expr;
        fallback = S("args");
    }
    while (expr.type == NConvert) {
        expr = expr.convert->body;
    }
    if (expr.type == NVar) {
        return expr.var->name;
    }
    return fallback;
}

static Error funcSynopsisInner(void *self, RichBlock b) {
    FuncHelp *help = self;
    NodeFunc *f = help->func;

    for (i32 i = 0; i < f->opts.len; i++) {
        TRY(ICALL(b, RichText->Text, NO_STYLE, S("[")));

        NodeOpt *opt = f->opts.a[i];
        for (i32 j = 0; j < opt->keys.len; j++) {
            TRY(RichPrint(
                b,
                NO_BREAK, opt->keys.a[j],
                j + 1 == opt->keys.len ? S("") : S("|")
            ));
        }
        Str type = argType(opt->var);
        bool expand = opt->var.type == NExpand;
        if (!expand && StrEqual(type, S("bool"))) {
            // nop
        } else if (type.len > 0) {
            TRY(RichPrint(b, S(" ("), ITALIC, type, S(")")));
        } else {
            TRY(RichPrint(b, S(" "), UNDERLINE, S("param")));
        }

        TRY(RichPrint(b, opt->var.type == NExpand ? S("...] ") : S("] ")));
    }

    for (i32 i = 0; i < f->groups.len; i++) {
        for (i32 j = 0; j < f->groups.a[i]->args.len; j++) {
            NodeArg *arg = f->groups.a[i]->args.a[j];
            if (arg->optional) {
                TRY(RichPrint(b, NO_BREAK, S("[")));
            }
            Str type = argType(arg->var);
            if (type.len > 0) {
                TRY(RichPrint(b, S("("), NO_BREAK, ITALIC, type, S(")")));
            }
            TRY(RichPrint(b, UNDERLINE, NO_BREAK, argName(arg->var)));
            if (arg->optional) {
                TRY(RichPrint(b, NO_BREAK, S("]")));
            } else if (arg->var.type == NExpand) {
                TRY(RichPrint(b, NO_BREAK, S("...")));
            }
            TRY(RichPrint(b, S(" ")));
        }
    }
    return RichPrint(b, S("\n"));
}

static Error funcSynopsis(void *self, RichBlock b) {
    FuncHelp *help = self;

    TRY(RichPrint(b, BOLD, help->name, S(" ")));
    i32 indent = MIN(10, 1 + (i32)StrMonoWidth(help->name));
    return DumpInRichBlock(
        b, MkIface(IndentStyle, &indent),
        MkFunc(Doc, funcSynopsisInner, help)
    );
}

static Error funcDescription(void *self, RichBlock b) {
    FuncHelp *help = self;
    return dumpComment(SHIFT(help->func->doc->text, 1), b);
}

static Error funcOption(void *self, RichBlock b) {
    NodeOpt *opt = self;
    if (opt->doc == NULL) {
        return NoError;
    }
    return dumpComment(opt->doc->text, b);
}

static int i32Cmp(const void *a, const void *b, void *self) {
    return *(const i32 *)a - *(const i32 *)b;
}

static Error funcOptions(void *self, RichBlock b) {
    FuncHelp *help = self;
    NodeFunc *f = help->func;

    assert(f->opts.len > 0);

    // estimate length of each header and compute 80th percentile
    i32s lens = MAKE_SLICE(i32s, f->opts.len, f->opts.len);
    defer { free(lens.a); }
    for (i32 i = 0; i < f->opts.len; i++) {
        NodeOpt *opt = f->opts.a[i];
        for (i32 j = 0; j < opt->keys.len; j++) {
            lens.a[i] += opt->keys.a[j].len + 1;
        }
        Str type = argTypeNoBool(opt->var);
        if (type.len > 0) {
            lens.a[i] += type.len + 2;
        }
    }
    QSORT(lens, i32Cmp, NULL);
    i32 targetWidth = MIN(LAST(lens), lens.a[lens.len * 8 / 10] + 4);

    i32 indent = 4;
    for (i32 i = 0; i < f->opts.len; i++) {
        NodeOpt *opt = f->opts.a[i];
        i32 width = 0;
        for (i32 j = 0; j < opt->keys.len; j++) {
            width += opt->keys.a[j].len + 1;
            TRY(RichPrint(
                b,
                BOLD, NO_BREAK, opt->keys.a[j],
                j + 1 == opt->keys.len ? S(" ") : S("|")
            ));
        }

        Str type = argTypeNoBool(opt->var);
        if (type.len > 0) {
            width += type.len + 2;
        }
        if (width < targetWidth) {
            TRY(RichPrint(b, F(.width = targetWidth-width), S("")));
        }
        if (type.len > 0) {
            TRY(RichPrint(b, S("("), ITALIC, type, S(")")));
        }
        TRY(RichPrint(b, width > targetWidth ? S("\n") : S(" ")));

        TRY(DumpInRichBlock(
            b,
            MkIface(IndentStyle, &indent),
            MkFunc(Doc, funcOption, opt)
        ));
    }
    return RichPrint(b, S("\n"));
}


TYPE_INFO(FuncHelp);
IMPLEMENT_CUSTOM(Doc, FuncSynopsisDoc, FuncHelp)
    .Dump = funcSynopsis,
END_IMPLEMENT
IMPLEMENT_CUSTOM(Doc, FuncDescriptionDoc, FuncHelp)
    .Dump = funcDescription,
END_IMPLEMENT
IMPLEMENT_CUSTOM(Doc, FuncOptionsDoc, FuncHelp)
    .Dump = funcOptions,
END_IMPLEMENT

static Error fileDescription(void *self, RichBlock b) {
    NodeFile *file = self;
    assert(file != NULL);
    assert(file->doc != NULL);
    return dumpComment(SHIFT(file->doc->text, 1), b);
}
IMPLEMENT_CUSTOM(Doc, NodeFileDescriptionDoc, NodeFile)
    .Dump = fileDescription,
END_IMPLEMENT

Str CommentSummary(CommentGroup *group) {
    if (group != NULL && group->text.len > 0) {
        return group->text.a[0];
    }
    return EmptyStr;
}
