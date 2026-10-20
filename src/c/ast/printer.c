// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"

#include "ast/printer.h"

static void indent(struct Format fmt, Writer w) {
    if (fmt.width >= 0) {
        FPutLit("\n", w);
        FRepeat(S("    "), fmt.width, w);
    }
}

void NodeFormat(Node n, struct Format fmt, Writer w) {
    if (fmt.verb == 't') {
        FPuts(NodeNames[n.type], w);
        return;
    }

    bool printBracket = fmt.plus || fmt.hash || fmt.verb == 'V';
    bool printType    = fmt.hash || fmt.verb == 'V';
    bool printField   = fmt.hash && fmt.plus;

    if (printBracket && fmt.width == -1) fmt.width = 0;
    if (printType)    FPuts(NodeNames[n.type], w);
    if (printBracket) FPutLit("{", w);

#define _FIELD(comma, _field_, pre, post, ...) ({       \
        if (printType) {                                \
            FPutLit(comma, w);                          \
        }                                               \
        if (printField) {                               \
            FPrintf(w, ".%s=", S(#_field_));            \
        }                                               \
        if (!printType && sizeof(pre) > 1) {            \
            FPutLit(pre, w);                            \
        }                                               \
        __VA_ARGS__;                                    \
        if (!printType && sizeof(post) > 1) {           \
            FPutLit(post, w);                           \
        }                                               \
    })

#define FIELD(comma, _type_, _field_, pre, post)         \
        _FIELD(comma, _field_, pre, post,              \
            NodeFormat(n._type_->_field_._node, fmt, w))

#define STRFIELD(comma, _type_, _field_, pre, post)      \
        _FIELD(comma, _field_, pre, post,                \
            FPrintf(w, printType ? "%q" : "%s", n._type_->_field_))

    switch (n.type) {
    case NNull:
        FPutLit("<null>", w);
        break;
    case NSel:
        FIELD("", sel, expr, "", "");
        _FIELD(", ", sels, "", "",
            for (i32 i = 0; i < n.sel->sels.len; i++) {
                NodeFormat(n.sel->sels.a[i]._node, fmt, w);
            });
        break;
    case NField:
        STRFIELD("", field, name, ".", "");
        break;
    case NIndex:
        FIELD("", index, index, "[", "]");
        break;
    case NSlice:
        FIELD("", slice, begin, "[", "..");
        FIELD("", slice, end,   "",  "]");
        break;
    case NAppend:
        if (!printType) {
            FPrintf(w, "[]");
        }
        break;
    case NColon:
        STRFIELD("", colon, fmt, ":", "");
        break;
    case NAt:
        STRFIELD("", at, fmt, "@", "");
        break;
    case NPathSel:
        _FIELD("", pathSel, ".", "",
            NodeFormat((Node){.type = NVar, .var = &n.pathSel->path}, fmt, w));
        break;
    case NUnderscore:
        if (!printType) {
            FPrintf(w, "_");
        }
        break;
    case NVar:
        STRFIELD("", var, name, "$", "");
        break;
    case NPath:
        if (!printType) {
            FPrintf(w, "$");
        }
        break;
    case NConvert:
        STRFIELD("", convert, fmt, "(", ")");
        FIELD("", convert, body, "", "");
        break;
    case NStr:
        STRFIELD("", str, str, "", "");
        break;
    case NNum:
        FPrintf(w, "%ld", n.num->whole);
        break;
    case NBool:
        FPuts(n.bool_->value ? S("true") : S("false"), w);
        break;
    case NNil:
        FPutLit("null", w);
        break;
    case NQuotedStr:
        if (!printBracket) FPutLit("\"", w);
        for (u32 i = 0; i < n.quotedStr->parts.len; i++) {
            Node part = n.quotedStr->parts.a[i]._node;
            NodeFormat(part, fmt, w);
        }
        if (!printBracket) FPutLit("\"", w);
        break;
    case NInlineExpr:
        FIELD("", inlineExpr, expr, "(", ")");
        break;
    case NInlineCmd:
        FIELD("", inlineCmd, cmd, "(", ")");
        break;
    case NCurry:
        if (printBracket && !printType) FPutLit("\\", w);
        FIELD("", curry, cmd, "(\\", ")");
        break;
    case NArray:
        if (printField) {
            FPutLit(".entries = ", w);
        }
        FPutLit("[", w);

        for (i32 i = 0; i < n.array->entries.len; i++) {
            NodeArrayEntry e = n.array->entries.a[i];
            NodeFormat(e.value._node, fmt, w);
            if (e.comma.type) {
                FPutLit(",", w);
            }
        }

        FPutLit("]", w);
        break;
    case NMap:
        if (!printBracket) FPutLit("{", w);
        if (printBracket) fmt.width += 1;

        for (i32 i = 0; i < n.map->entries.len; i++) {
            if (i) FPutLit(",", w);

            NodeMapEntry e = n.map->entries.a[i];
            if (printBracket) indent(fmt, w);
            _FIELD("", key,   "", ": ", NodeFormat(e.key._node, fmt, w));
            _FIELD("", value, "", "",   NodeFormat(e.value._node, fmt, w));
        }

        if (printBracket) {
            fmt.width -= 1;
            indent(fmt, w);
        }
        if (!printBracket) FPutLit("}", w);
        break;
    case NUnary:
        _FIELD("", op, "", "",
            FPrintf(w, printType ? "%q" : "%s", IDX(UnaryOps, n.unary->op).text));
        FIELD(", ", unary, expr, "", "");
        break;
    case NOpt:
        _FIELD("", keys, "", "",
            if (printBracket) {
                FPrintf(w, "%v", MkIface(StrsTI, &n.opt->keys));
            } else {
                for (i32 i = 0; i < n.opt->keys.len; i++) {
                    if (i) FPutLit("|", w);
                    FPrintf(w, "%s", n.opt->keys.a[i]);
                }
            });
        if (!printBracket) {
            FPutLit("=", w);
        }
        FIELD(", ", opt, var, "", "");
        break;
    case NArg:
        NodeFormat(n.arg->var._node, fmt, w);
        break;
    case NFunc:
        if (!printType) {
            FPrintf(w, "fn ");
        }
        _FIELD("", names, "", "",
            if (printBracket) FPutLit("{", w);
            for (i32 i = 0; i < n.func->names.len; i++) {
                if (i) {
                    FPrintf(w, printBracket ? ", " : " ");
                }
                FPrintf(w, printType ? "%+q" : "%s", n.func->names.a[i]);
            }
            if (printBracket) FPutLit("}", w);
        );
        
        _FIELD(", ", opts, " ", "",
            if (printBracket) {
                FPutLit("{", w);
                fmt.width += 1;
            }
            for (i32 i = 0; i < n.func->opts.len; i++) {
                if (printBracket) {
                    indent(fmt, w);
                    FPutLit("{", w);
                } else if (i) {
                    FPutLit(" ", w);
                }
                NodeOpt *opt = n.func->opts.a[i];
                NodeFormat(NodeOptToNode(opt), fmt, w);
                if (printBracket) {
                    FPutLit("},", w);
                }
            }

            if (printBracket) {
                fmt.width -= 1;
                indent(fmt, w);
                FPutLit("},", w);
            }
        );
        _FIELD(", ", groups, " ", "",
            if (printBracket) {
                FPutLit("{", w);
                fmt.width += 1;
            }
            for (i32 i = 0; i < n.func->groups.len; i++) {
                if (printBracket) {
                    indent(fmt, w);
                    FPutLit("{", w);
                } else if (i) {
                    FPutLit(" ", w);
                }
                NodeArgGroup *group = n.func->groups.a[i];

                _FIELD("", args, "", "",
                    if (printBracket) FPutLit("{", w);
                    for (i32 j = 0; j < group->args.len; j++) {
                        if (j) FPrintf(w, printBracket ? ", " : " ");
                        NodeFormat(NodeArgToNode(group->args.a[j]), fmt, w);
                    }
                    if (printBracket) FPutLit("}", w);
                );

                Str delim = S("");
                if (group->delim[0].type) {
                    delim = S(" -- ");
                }
                _FIELD(", ", delim, " ", " ",
                    FPrintf(w, printBracket ? "%+q" : "%s", delim);
                );

                if (printBracket) {
                    FPutLit("},", w);
                }
            }
            if (printBracket) {
                fmt.width -= 1;
                indent(fmt, w);
                FPutLit("},", w);
            }
        );

        FIELD(" ", func, body, "", "");

        break;
    case NBinary:
        FIELD("", binary, left, "(", "");
        _FIELD(", ", op, " ", " ",
            FPrintf(w, printType ? "%q" : "%s", IDX(ExprOps, n.binary->op).text));
        FIELD(", ", binary, right, "", ")");
        break;
    case NWord:
        if (printBracket && printType) {
            fmt.width += 1;
        }
        for (i32 i = 0; i < n.word->exprs.len; i++) {
            if (printBracket && printType) indent(fmt, w);
            NodeFormat(n.word->exprs.a[i]._node, fmt, w);
        }
        if (printBracket && printType) {
            fmt.width -= 1;
            indent(fmt, w);
        }
        break;
    case NExec:
        if (printBracket) {
            fmt.width += 1;
        }
        for (u32 i = 0; i < n.exec->words.len; i++) {
            if (printBracket) indent(fmt, w);

            NodeFormat(n.exec->words.a[i]._node, fmt, w);
            if (printType) {
                FPutLit(", ", w);
            } else if (i + 1 != n.exec->words.len) {
                FPutLit(" ", w);
            }
        }
        if (printBracket) {
            fmt.width -= 1;
            indent(fmt, w);
        }
        break;
    case NForward:
        FPutLit(">> ", w);
        NodeFormat(n.forward->cmd._node, fmt, w);
        break;
    case NRedirect:
        NodeFormat(n.redirect->cmd._node, fmt, w);
        if (printType) {
            FPutLit(", ", w);
        } else switch (n.redirect->direction) {
        case NRTo:     FPutLit(" > ",  w); break;
        case NRAppend: FPutLit(" >> ", w); break;
        case NRFrom:   FPutLit(" < ",  w); break;
        }
        NodeFormat(n.redirect->file._node, fmt, w);
        break;
    case NCmdStmt:
        FIELD("", cmdStmt, cmd, "", "");
        break;
    case NBinCmd: {
        enum CmdOperator op = n.binCmd->op;
        if (!printBracket) {
            NodeFormat(n.binCmd->left._node, fmt, w);
            FPrintf(w, " %s ", IDX(CmdOps, op).text);
            NodeFormat(n.binCmd->right._node, fmt, w);
        } else {
            fmt.width += 1; 

            indent(fmt, w);
            FIELD("", binCmd, left, "", "");
            FPutLit(",", w);

            indent(fmt, w);
            _FIELD("", op, "", "", FPrintf(w, "%q", IDX(CmdOps, op).text));
            FPutLit(",", w);

            indent(fmt, w);
            FIELD("", binCmd, right, "", "");
            FPutLit(",", w);

            fmt.width -= 1; 
            indent(fmt, w);
        }
        break;
    }

    case NFor: 
        if (printType) fmt.width += 1;

        if (!printType) FPutLit("for", w);

        if (printType) indent(fmt, w);
        FIELD("", for_, vars[0], " ", " ");

        if (n.for_->vars[1].type) {
            if (printType) indent(fmt, w);
            FIELD("", for_, vars[1], ", ", " ");
        }
        if (n.for_->iterator.type) {
            if (printType) indent(fmt, w);
            FIELD("", for_, iterator, "in ", " ");
        }

        if (printType) indent(fmt, w);
        FIELD("", for_, chain, "", "");

        if (printType) fmt.width -= 1;
        break;

    case NForIf:
        if (!printType) FPutLit("if", w);
        FIELD("", forIf, cond, " ", " ");
        FIELD("", forIf, chain, " ", " ");

        break;

    case NBlock:
        if (!printBracket) FPutLit("{", w);
        if (fmt.width < 0) fmt.width = 0;
        fmt.width += 1;

        for (i32 i = 0; i < n.block->stmts.len; i++) {
            indent(fmt, w);
            NodeFormat(n.block->stmts.a[i]._node, fmt, w);
        }

        fmt.width -= 1;
        indent(fmt, w);
        if (!printBracket) FPutLit("}", w);
        break;

    case NArrow:
        if (!printBracket) FPutLit("-> ", w);
        if (fmt.width < 0) fmt.width = 0;
        fmt.width += 1;

        if (n.arrow->cmd.type) {
            FIELD("", arrow, cmd, "", "");
        } else {
            FIELD("", arrow, expr, "", "");
        }
        break;

    case NIf:
        if (!printType) FPutLit("if", w);
        FIELD("", if_, cond, " ", " ");
        FIELD("", if_, then, " ", " ");
        if (n.if_->otherwise.type) {
            if (!printField) FPutLit("else", w);
            FIELD("", if_, otherwise, " ", " ");
        }
        break;

    case NWhile:
        if (!printType) FPutLit("while", w);
        FIELD("", while_, cond, " ", " ");
        FIELD("", while_, body, " ", " ");
        break;

    case NSwitch: case NSelect: 
        NOT_IMPLEMENTED();
    case NAssign:
        if (printBracket) FPutLit("{", w);
        for (i32 i = 0; i < n.assign->left.len; i++) {
            NodeFormat(n.assign->left.a[i]._node, fmt, w);
            if (i < n.assign->leftCommas.len) {
                FPutLit(", ", w);
            }
        }
        if (printBracket) FPutLit("}", w);

        if (n.assign->op) {
            FPrintf(w, " %s= ", IDX(AssignOps, n.assign->op).text);
        } else if (n.assign->isDeclare) {
            FPutLit(" := ", w);
        } else {
            FPutLit(" = ", w);
        }

        if (n.assign->rightCmd.type) {
            FIELD("", assign, rightCmd, "", "");
            break;
        }

        if (printBracket) FPutLit("{", w);
        for (i32 i = 0; i < n.assign->right.len; i++) {
            NodeFormat(n.assign->right.a[i]._node, fmt, w);
            if (i < n.assign->rightCommas.len) {
                FPutLit(", ", w);
            }
        }
        if (printBracket) FPutLit("}", w);
        break;
    case NExpand:
        FIELD("", expand, expr, "", "...");
        break;
    case NImport:
        if (!printType) FPutLit("import ", w);
        STRFIELD("", import, name, "", "");
        return;

    case NFile:
        for (i32 i = 0; i < n.file->stmts.len; i++) {
            NodeFormat(n.file->stmts.a[i]._node, fmt, w);
        }
        break;
    };

#   undef _FIELD
#   undef FIELD
#   undef STRFIELD

    if (printBracket) {
        FPutLit("}", w);
    }
}

static Error nodeFormat(void *self, struct Format fmt, Writer w) {
    Node *node = self;
    NodeFormat(*node, fmt, w);
    return NoError;
}

TYPE_INFO(Node, .Format = nodeFormat);

IMPLEMENT(Formatter, Node)
    .Format = nodeFormat,
END_IMPLEMENT

bool rangePrinter(Node n, void *arg, Nodes stack) {
    Writer *w = arg;
    FPrintf(
        *w, "[%4d, %4d) %s %s\n",
        n.base->range.begin, n.base->range.end,
        SUBSLICE(spaces, 0, stack.len * 3),
        NodeNames[n.type]
    );
    return false;
}

void NodeRangePrinter(Node node, Writer w) {
    NodeWalkEx(node, rangePrinter, &w);
}
