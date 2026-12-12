// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "core/buffered_io.h"
#include "core/defer.h"
#include "core/fmt.h"
#include "core/strbuf.h"
#include "core/unicode.h"

#include "parser/parser.h"

typedef struct {
    Arena *a;

    Str src;
    Lexems lexems;
    CommentGroups comments;
    SourceErrors errs;
    SourcePos offset;

    Str currentStatementIndent;

    u32 pos;
    i32 commentPos;
    i32 traceDepth;
} parser;

#if 1
#define _TRACE(p)
#define _TRACEF(p, fmt, ...)
#define PRINTF(p, fmt, ...)

#else
#define ENABLE_PARSER_TRACE

// TODO: switch to core/fmt.h
#define _TRACE(p)                               \
    traceIn(p, __FUNCTION__, ":\n");            \
    defer { traceOut(p, __FUNCTION__); }

#define _TRACEF(p, fmt, ...)                    \
    traceIn(p, __FUNCTION__, " ");              \
    Printf(fmt ":\n", __VA_ARGS__);             \
    defer { traceOut(p, __FUNCTION__); }

#define PRINTF(p, fmt, ...) traceIndent(p); Printf(fmt "\n", ##__VA_ARGS__);

static void traceIndent(parser *p) {
    Printf("%4d ", p->pos);
    for (i32 i = 0; i < p->traceDepth; i++) {
        if (i % 8 == 7) {
            Printf(": ");
        } else if (i % 4 == 3) {
            Printf("- ");
        } else if (i % 2 == 1) {
            Printf("· ");
        } else {
            Printf("  ");
        }
    }
}

static void traceIn(parser *p, const char *func, const char *postfix) {
    traceIndent(p);
    p->traceDepth++;
    Printf("%zs%zs", func, postfix);
}

static void traceOut(parser *p, const char *func) {
    p->traceDepth--;
}

#endif

static Lexem cur(parser *p);
static bool  eof(parser *p) { return p->pos >= p->lexems.len; }

static void errorf(parser *p, const char *fmt, ...) {
    Lexem lexem = eof(p) ? LAST(p->lexems) : cur(p);
    SourceRange range = {
        .begin = p->offset + lexem.begin,
        .end   = p->offset + lexem.end,
    };

    va_list ap;
    va_start(ap, fmt);
    struct SourceError *err = MkSourceError(range, fmt, ap);
    va_end(ap);

    PRINTF(p, "ERROR: %s", err->msg);

    APPEND(p->errs, err);
}

// base creates a NodeBase with SourceRange that begins at lexem `begin` and
// ends at before the current p->pos
static NodeBase base(parser *p, i32 begin) {
    if (begin >= p->lexems.len) {
        return (NodeBase){ (SourceRange){ p->offset, p->offset } };
    }

    i32 end;
    if (p->pos > 0) {
        end = IDX(p->lexems, p->pos-1).end;
    } else if (!eof(p)) {
        end = IDX(p->lexems, p->pos).space;
    } else {
        end = p->src.len;
    }
    return (NodeBase){
        .range.begin = p->offset + IDX(p->lexems, begin).begin,
        .range.end   = p->offset + end,
    };
}

static Str chopStrFromSourceRange(parser *p, SourceRange range) {
    range.begin -= p->offset;
    range.end   -= p->offset;
    return SUBSLICE(p->src, range.begin, range.end);
}

static Lexem cur(parser *p) {
    if (p->pos >= p->lexems.len) {
        return (Lexem){};
    }
    return IDX(p->lexems, p->pos);
}

static Str curText(parser *p) {
    Lexem this = cur(p);
    return StrSlice(p->src, this.begin, this.end);
}

static bool curSpaced(parser *p) {
    if (eof(p)) {
        return false;
    }
    Lexem this = cur(p);
    return this.space < this.begin;
}

static Str curFull(parser *p) {
    Lexem this = cur(p);
    return StrSlice(p->src, this.space, this.end);
}

static Str peekFull(parser *p) {
    if (p->pos + 1 >= p->lexems.len) {
        return (Str){};
    }

    Lexem next = p->lexems.a[p->pos + 1];
    return StrSlice(p->src, next.space, next.end);
}


// next return a current lexem and moves position to a next lexem
static Lexem next(parser *p) {
    assert(!eof(p));

    Lexem l = cur(p);

#ifdef ENABLE_PARSER_TRACE
    {
        traceIndent(p);
        DECL_BUF_WRITER(buf, StdOut, 128);
        LexemFormat(p->src, l, buf);
        FPutLit("\n", buf);
    }
#endif

    p->pos++;

    return l;
}

static void backtrack(parser *p, u32 pos) {
    p->pos = pos;

#ifdef ENABLE_PARSER_TRACE
    i32 diff = (i32)p->pos - (i32)pos;
    traceIndent(p);
    Printf("(backtrack %d)\n", diff);
#endif
}

static bool lexemType(parser *p, enum Lex type) {
    if (eof(p)) {
        return false;
    }

    return p->lexems.a[p->pos].type == type;
}

static bool lexemText(parser *p, Str expected) {
    if (eof(p)) {
        return false;
    }

    return StrEqual(curText(p), expected);
}

static bool hasPrefix(parser *p, Str expected) {
    if (eof(p)) {
        return false;
    }
    return StrHasPrefix(
        SUBSLICE(p->src, IDX(p->lexems, p->pos).begin, p->src.len),
        expected
    );
}

#define CONSUME_ALL(p, ...)                             \
    do {                                                \
        enum Lex lexTypes[] = { __VA_ARGS__ };          \
        consumeAll(p, ARRAY_LEN(lexTypes), lexTypes);   \
    } while (0)

// consumeAll(p, 2, LComment, LNewline) will consume all upcoming lexems of
// the specified types
static void consumeAll(parser *p, int n, enum Lex types[n]) {
    while (!eof(p)) {
        bool found = false;
        for (int i = 0; i < n; i++) {
            if (lexemType(p, types[i])) {
                next(p);
                found = true;
                break;
            }
        }
        if (!found) {
            return;
        }
    }
}


static Lexem expect(parser *p, enum Lex type, Str text) {
    if (!lexemType(p, type) || !lexemText(p, text)) {
        return (Lexem){};
    }
    Lexem out = cur(p);
    next(p);
    return out;
}

static Lexem expectSymbol(parser *p, Str text) {
    return expect(p, LSymbol, text);
}

static Lexem expectSymbolSkip(parser *p, Str text) {
    CONSUME_ALL(p, LNewline, LIndent);
    return expect(p, LSymbol, text);
}

static bool expectSymbols(parser *p, Str text, int n, Lexem *lexems) {
    if (!hasPrefix(p, text)) {
        return false;
    }

    _TRACEF(p, "%q", text);

    assert(n == 0 || text.len <= n);
    u32 oldPos = p->pos;
    for (i32 i = 0; i < text.len; i++) {
        if (eof(p)
            || !lexemType(p, LSymbol)
            || (i != 0 && curSpaced(p))
            || curText(p).len != 1
            || curText(p).a[0] != text.a[i]
        ) {
            p->pos = oldPos;
            return false;
        }

        p->pos++;
    }

    p->pos = oldPos;
    for (i32 i = 0; i < text.len; i++) {
        Lexem l = next(p);
        if (n) {
            lexems[i] = l;
        }
    }
    return true;
}

// indentWeakCompare takes two indent strings -- reference and comparee -- and
// checks whether comparee is more indented than base. If that's the case, it
// returns 1; if they're identical or base is lower, it returns 0.
//
// Since this parser is supposed to be used not only by interpreter, but also
// by formatting tools, it tries to handle situations when both tabs and spaces
// are used, but without too much of a guess work:
//
//      REF         CMD         RETURN  COMMENT
//      ""          "\t"        1
//      "\t"        "\t"        0
//      "    "      "\t"        -1      can't compare tab to spaces
//      "  \t"      "  \t  "    1       cmp fully includes ref and has some
//                                      extra spaces, so it's definetly bigger
static int indentWeakCompare(Str ref, Str cmp) {
    if (cmp.len <= ref.len) {
        return StrEqual(cmp, StrSlice(ref, 0, cmp.len)) ? 0 : -1;
    } else {
        return StrEqual(ref, StrSlice(cmp, 0, ref.len)) ? 1 : -1;
    }
}

static void stayIndented(parser *p) {
    _TRACE(p);

    if (eof(p) || cur(p).type != LNewline) {
        return;
    }
    CONSUME_ALL(p, LNewline, LIndent);
    p->pos--;

    switch (cur(p).type) {
    default:
        Panicf("not reachable");

    case LNewline:
        // we got a line without indent, stop here
        break;

    case LIndent:
        int res = indentWeakCompare(p->currentStatementIndent, curText(p));
        if (res == 1) {
            // we jumped to code that is properly indented, stay there
            p->pos++;
        } else if (res == 0) {
            // code is not indented, return to LNewline
            p->pos--;
        } else {
            p->pos--;
            errorf(p, "Bad indent: tabs and spaces in this line are used inconsistently versus the indent in a previous statement");
        }
        return;
    }
}

static bool statementContinues(parser *p) {
    _TRACE(p);

    if (eof(p)) {
        return false;
    }

    switch (cur(p).type) {
    default:
        // we're in a middle of a something
        return false;
    case LComment: case LNewline: case LIndent:
    }

    // find next code block
    u32 oldPos = p->pos;
    PRINTF(p, "save pos");
    CONSUME_ALL(p, LComment, LNewline, LIndent);
    if (eof(p)) {
        return false;
    }

    p->pos--;
    switch (cur(p).type) {
    case LIndent:
        int res = indentWeakCompare(p->currentStatementIndent, curText(p));
        if (res == 1) {
            PRINTF(p, "continuation found: %q > %q", curText(p), p->currentStatementIndent);
            p->pos++;
            return true;
        }

        backtrack(p, oldPos);
        if (res == 0) {
            return false;
        }
        errorf(p, "Bad indent: tabs and spaces in this line are used inconsistently versus the indent in a previous statement");
        return false;

    case LNewline:
        backtrack(p, oldPos);
        return false;

    default:
        abort();
    }
}


static bool strAdjLines(Str a) {
    if (a.len > 0 && a.a[0] == '\r') {
        a = SHIFT(a, 1);
    }
    if (a.len > 0 && a.a[0] == '\n') {
        a = SHIFT(a, 1);
    }
    for (isize i = 0; i < a.len; i++) {
        switch (a.a[i]) {
        case ' ': case '\t':
            continue;
        default:
            return false;
        }
    }
    return true;
}

static CommentGroup *commentBefore(parser *p, u32 pos) {
    if (pos >= p->lexems.len || p->commentPos >= p->comments.len) {
       return NULL;
    }

    SourcePos begin = p->offset + p->lexems.a[pos].space;
    for (; p->commentPos + 1 < p->comments.len; p->commentPos++) {
        if (p->comments.a[p->commentPos+1].range.end >= begin) {
            break;
        }
    }
    CommentGroup *comment = &IDX(p->comments, p->commentPos);
    if (comment->range.end >= begin) {
        return NULL;
    }

    Str inbetween = SUBSLICE(
        p->src, comment->range.end - p->offset, begin - p->offset
    );
    if (!strAdjLines(inbetween)) {
        return NULL;
    }
    return comment;
}

static CommentGroup *commentAfter(parser *p, u32 pos) {
    if (pos >= p->lexems.len || p->commentPos >= p->comments.len) {
       return NULL;
    }

    SourcePos end = p->offset + p->lexems.a[pos].end;
    for (; p->commentPos < p->comments.len; p->commentPos++) {
        if (end <= p->comments.a[p->commentPos].range.begin) {
            break;
        }
    }
    if (p->commentPos >= p->comments.len) {
        return NULL;
    }
    CommentGroup *comment = &IDX(p->comments, p->commentPos);
    Str inbetween = SUBSLICE(
        p->src, end - p->offset, comment->range.begin - p->offset
    );
    if (!strAdjLines(inbetween)) {
        return NULL;
    }
    return comment;
}

// and now the actual grammar

static bool isXStr(parser *p);
static bool isBareword(parser *p);
static bool isCommand(parser *p);
static bool isDeclaration(parser *p);
static bool isExpression(parser *p);
static bool isNumber(parser *p);
static bool isPrimaryInBareword(parser *p);

static NodeCmd   command(parser *p);
static NodeCmd   primaryCommand(parser *p);
static NodeExpr  declaration(parser *p);
static NodeExpr  expression(parser *p);
static NodeExpr  primaryBase(parser *p, bool isDecl);
static NodeExpr  primary(parser *p, bool isDecl);
static NodeStmts statements(parser *p);

static NodeExpr maybeNumber(parser *p) {
    _TRACE(p);
    i32 begin = p->pos;

    i8 sign;
    if (lexemText(p, S("-"))) {
        next(p);
        sign = -1;
    } else if (lexemText(p, S("+"))) {
        next(p);
        sign = +1;
    } else {
        sign = +1;
    }

    if (!lexemType(p, LWord)) {
        return (NodeExpr){};
    }

    Str in = curText(p);
    NodeNum out = {};

    i32 i = 0;
    i64 numBase = 10;
    bool hasBase = false;
    if (in.len > 2 && in.a[0] == '0') {
        hasBase = true;
        switch (in.a[1]) {
        case 'b': i += 2; numBase = 2;  break;
        case 'o': i += 2; numBase = 8;  break;
        case 'd': i += 2; numBase = 10; break;
        case 'x': i += 2; numBase = 16; break;
        case '0' ... '9':
            hasBase = false;
            break;
        default:
            i = 1;
            goto badNumber;
        }
    }

    for (; i < in.len; i++) {
        i64 n = 0;
        switch (in.a[i]) {
        case '_':
            continue;
        case '0' ... '9':
            n = in.a[i] - '0';
            break;
        case 'a' ... 'f':
        case 'A' ... 'F':
            n = (in.a[i] & 0x0F) + 0x0A - 1;
            break;
        default:
            goto badNumber;
        }
        if (n >= numBase) {
            goto badNumber;
        }
        out.whole *= numBase;
        out.whole += n;
    }
    out.whole *= sign;
    next(p);

    if (hasPrefix(p, S(".."))) {
        // this is probably a slice or expand operation, not a number literal, pass
    } else if (!hasBase && expectSymbol(p, S(".")).type) {
        in = curText(p);
        if (cur(p).type != LWord) {
            goto badNumber;
        }
        const static f64 pwrs[] = {
            1e-01, 1e-02, 1e-03, 1e-04, 1e-05, 1e-06, 1e-07, 1e-08,
            1e-09, 1e-10, 1e-11, 1e-12, 1e-13, 1e-13, 1e-14, 1e-15,
            1e-16, 1e-17, 1e-18, 1e-19, 1e-20, 1e-21, 1e-22, 1e-23,
            1e-24, 1e-25, 1e-26, 1e-27, 1e-28, 1e-29, 1e-30, 1e-31,
        };
        out.frac = 0;
        for (i = 0; i < MIN(in.len, (isize)ARRAY_LEN(pwrs)); i++) {
            switch (in.a[i]) {
            case '_':
                break;
            case '0' ... '9':
                out.frac += pwrs[i] * (f64)(in.a[i] - '0');
                break;
            default:
                goto badNumber;
            }
        }
        next(p);

        out.frac *= sign;
        out.fp = true;
    }

    out.base = base(p, begin);
    out.src = chopStrFromSourceRange(p, out.base.range);
    ARENA_NEW(p->a, NodeNum, ptr) out;
    return NodeNumToExpr(ptr);

badNumber:
    errorf(p, "Unexpected character '%c' (0x%02x) in a number",
        in.a[i], in.a[i]);
    return (NodeExpr){};
}

static NodeExpr maybeWordExpr(parser *p) {
    _TRACE(p);

    i32 pos = p->pos;
    if (expect(p, LWord, S("true")).type != LNull) {
        ARENA_NEW(p->a, NodeBool, out) {
            .base = base(p, pos),
            .value = true
        };
        return NodeBoolToExpr(out);
    } else if (expect(p, LWord, S("false")).type != LNull) {
        ARENA_NEW(p->a, NodeBool, out) {
            .base = base(p, pos),
            .value = false
        };
        return NodeBoolToExpr(out);
    } else if (expect(p, LWord, S("null")).type != LNull) {
        ARENA_NEW(p->a, NodeNil, out) {
            .base = base(p, pos),
        };
        return NodeNilToExpr(out);
    }

    return (NodeExpr){};
}

static NodeExpr var(parser *p) {
    _TRACE(p);
    i32 begin = p->pos;
    Lexem dollar = expectSymbol(p, S("$"));
    assert(dollar.type != LNull);

    if (!eof(p) && !curSpaced(p) && lexemType(p, LWord)) {
        ARENA_NEW(p->a, NodeVar, out) {
            .dollar = dollar,
            .name = curText(p),
        };
        next(p);
        out->base = base(p, begin);
        return NodeVarToExpr(out);
    } else {
        ARENA_NEW(p->a, NodePath, out) {
            .base = base(p, begin),
            .dollar = dollar,
        };
        return NodePathToExpr(out);
    }
}

static NodeExpr map(parser *p, bool isDecl) {
    _TRACE(p);

    i32 begin = p->pos;
    ARENA_NEW(p->a, NodeMap, out) {
        .left = expectSymbol(p, S("{")),
    };
    assert(out->left.type);

    while (!eof(p)) {
        CONSUME_ALL(p, LComment, LNewline, LIndent);
        if (lexemText(p, S("}"))) {
            break;
        }

        NodeMapEntry entry = {};
        if (lexemType(p, LWord)) {
            ARENA_NEW(p->a, NodeStr, s) {
                .str = curText(p),
            };
            next(p);
            s->base = base(p, p->pos-1);
            entry.key = NodeStrToExpr(s);
        } else {
            entry.key = primaryBase(p, false);
        }

        CONSUME_ALL(p, LComment, LNewline, LIndent);
        entry.colon = expectSymbol(p, S(":"));
        if (!entry.colon.type) {
            errorf(p, "expected ':' to separate key and value in map");
        }

        CONSUME_ALL(p, LComment, LNewline, LIndent);
        entry.value = isDecl ? declaration(p) : expression(p);

        entry.comma = expectSymbol(p, S(","));
        APPEND_ARENA(p->a, out->entries, entry);
        if (!entry.comma.type) {
            break;
        }
    }

    out->right = expectSymbol(p, S("}"));
    out->base = base(p, begin);
    if (!out->right.type) {
        errorf(p, "a map declaration should end with '}'");
    }

    return NodeMapToExpr(out);
}

static NodeExpr list(parser *p, bool isDecl) {
    _TRACE(p);

    i32 begin = p->pos;
    Lexem left = expectSymbol(p, S("["));

    CONSUME_ALL(p, LNewline, LIndent);

    if (!isDecl && isCommand(p) && !lexemText(p, S("]"))) {
        NodeCmd cmd = command(p);

        ARENA_NEW(p->a, NodeListCmd, out) {
            .left = left,
            .cmd = cmd,
            .right = expectSymbolSkip(p, S("]")),
        };
        out->base = base(p, begin);
        if (out->right.type == LNull) {
            errorf(p, "Closing ']' for the inline command is not found");
        }
        return NodeListCmdToExpr(out);
    }

    ARENA_NEW(p->a, NodeList, out) {
        .left = left,
    };

    NodeListEntries entries = {};
    defer { free(entries.a); };

    for (;;) {
        out->right = expectSymbolSkip(p, S("]"));
        if (out->right.type) {
            break;
        }

        i32 entryBegin = p->pos;
        NodeListEntry entry = {};
        entry.value = isDecl ? declaration(p) : expression(p);
        entry.comma = expectSymbol(p, S(","));
        entry.base = base(p, entryBegin);
        APPEND(entries, entry);
        if (entry.comma.type) {
            continue;
        }

        out->right = expectSymbolSkip(p, S("]"));
        if (!out->right.type) {
            errorf(p, "expecting closing ']' after the last element of a list");
        }
        break;
    }

    out->base = base(p, begin);
    out->entries = ARENA_COPY_SLICE(p->a, NodeListEntries, entries);
    return NodeListToExpr(out);
}

static NodeExpr parens(parser *p) {
    _TRACE(p);
    assert(lexemText(p, S("(")));
    i32 first = p->pos;
    Lexem left = next(p);

    if (isCommand(p)) {
        NodeCmd cmd = command(p);

        ARENA_NEW(p->a, NodeInlineCmd, out) {
            .left = left,
            .cmd = cmd,
            .right = expectSymbol(p, S(")")),
        };
        out->base = base(p, first);
        if (out->right.type == LNull) {
            errorf(p, "Closing ')' for the inline command is not found");
        }
        return NodeInlineCmdToExpr(out);
    } else {
        NodeExpr expr = expression(p);
        ARENA_NEW(p->a, NodeInlineExpr, out) {
            .left = left,
            .expr = expr,
            .right = expectSymbol(p, S(")")),
        };
        out->base = base(p, first);
        if (out->right.type == LNull) {
            errorf(p, "Closing ')' for inline expression is not found");
        }

        return NodeInlineExprToExpr(out);
    }
}

static NodeExpr convert(parser *p) {
    _TRACE(p);
    i32 begin = p->pos;
    ARENA_NEW(p->a, NodeConvert, out) {
        .left = expectSymbol(p, S("(")),
    };
    if (cur(p).type != LWord) {
        errorf(p, "Expected format name");
    } else {
        out->fmt = curText(p);
        next(p);
    }
    out->right = expectSymbol(p, S(")"));
    if (!out->right.type) {
        errorf(p, "Expected closing ')' for convert expression");
    }

    out->body = primary(p, true);
    out->base = base(p, begin);
    return NodeConvertToExpr(out);
}

static NodeExpr singleQuote(parser *p) {
    _TRACE(p);
    i32 begin = p->pos;
    Lexem left = expectSymbol(p, S("'"));
    assert(left.type != LNull);

    ARENA_NEW(p->a, NodeQuotedStr, out) {
        .left = left,
    };

    if (lexemType(p, LQuote)) {
        i32 quoteBegin = p->pos;
        ARENA_NEW(p->a, NodeStr,  str) {
            .str = curFull(p)
        };
        next(p);
        str->base = base(p, quoteBegin);
        ARENA_NEW(p->a, NodeExpr, parts) {.type = NStr, .str = str};
        out->parts = (NodeExprs){parts, 1};
    }

    out->right = expectSymbol(p, S("'"));
    if (out->right.type == LNull) {
        errorf(p, "Single quote string is not closed");
    }

    out->base = base(p, begin);
    return NodeQuotedStrToExpr(out);
}

static i32 hexDigit(parser *p, unsigned char c) {
    switch (c) {
    case '0'...'9': return c - '0' + 0x0;
    case 'A'...'F': return c - 'A' + 0xA;
    case 'a'...'f': return c - 'a' + 0xA;
    default:
        errorf(p, "not a hex digit: '%c' (%d)", c, c);
        return 0;
    }
}

static NodeExpr escapeSequence(parser *p) {
    _TRACE(p);
    Str s = curText(p);
    assert(s.len >= 2);
    assert(s.a[0] == '\\');

    static const char escapes[256] = {
        0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
        0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
        0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,
        0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e, 0x1f,
        0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27,
        0x28, 0x29, 0x2a, 0x2b, 0x2c, 0x2d, 0x2e, 0x2f,
        0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37,
        0x38, 0x39, 0x3a, 0x3b, 0x3c, 0x3d, 0x3e, 0x3f,
        0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47,
        0x48, 0x49, 0x4a, 0x4b, 0x4c, 0x4d, 0x4e, 0x4f,
        0x50, 0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57,
        0x58, 0x59, 0x5a, 0x5b, 0x5c, 0x5d, 0x5e, 0x5f,
        0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67,
        0x68, 0x69, 0x6a, 0x6b, 0x6c, 0x6d, 0x6e, 0x6f,
        0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77,
        0x78, 0x79, 0x7a, 0x7b, 0x7c, 0x7d, 0x7e, 0x7f,
        0x80, 0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87,
        0x88, 0x89, 0x8a, 0x8b, 0x8c, 0x8d, 0x8e, 0x8f,
        0x90, 0x91, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97,
        0x98, 0x99, 0x9a, 0x9b, 0x9c, 0x9d, 0x9e, 0x9f,
        0xa0, 0xa1, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7,
        0xa8, 0xa9, 0xaa, 0xab, 0xac, 0xad, 0xae, 0xaf,
        0xb0, 0xb1, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7,
        0xb8, 0xb9, 0xba, 0xbb, 0xbc, 0xbd, 0xbe, 0xbf,
        0xc0, 0xc1, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7,
        0xc8, 0xc9, 0xca, 0xcb, 0xcc, 0xcd, 0xce, 0xcf,
        0xd0, 0xd1, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7,
        0xd8, 0xd9, 0xda, 0xdb, 0xdc, 0xdd, 0xde, 0xdf,
        0xe0, 0xe1, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7,
        0xe8, 0xe9, 0xea, 0xeb, 0xec, 0xed, 0xee, 0xef,
        0xf0, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7,
        0xf8, 0xf9, 0xfa, 0xfb, 0xfc, 0xfd, 0xfe, 0xff
    };

    Str out = S("?");
    switch (s.a[1]) {
    case 'a': out = (Str){ escapes + (int)'\a',  1 }; break;
    case 'b': out = (Str){ escapes + (int)'\b',  1 }; break;
    case 'n': out = (Str){ escapes + (int)'\n',  1 }; break;
    case 'r': out = (Str){ escapes + (int)'\r',  1 }; break;
    case 't': out = (Str){ escapes + (int)'\t',  1 }; break;
    case 'v': out = (Str){ escapes + (int)'\v',  1 }; break;
    case '\"':out = (Str){ escapes + (int)'\"',  1 }; break;
    case '\\':out = (Str){ escapes + (int)'\\',  1 }; break;
    case '$': out = (Str){ escapes + (int)'$',   1 }; break;
    case '{': out = (Str){ escapes + (int)'{',   1 }; break;
    case '(': out = (Str){ escapes + (int)'(',   1 }; break;
    case '*': out = (Str){ escapes + (int)'*',   1 }; break;
    case '~': out = (Str){ escapes + (int)'~',   1 }; break;
    case 'x': {
        if (s.len != 4) {
            errorf(p, "\\x needs exactly two hex digits");
        } else {
            i32 code = hexDigit(p, s.a[2]) << 4 | hexDigit(p, s.a[3]);
            assert(code >= 0 && code <= 255);
            out = (Str){ escapes + code, 1 };
        }
        break;
    }
    default:
        PANICF("\\%c is not yet implemented", s.a[1]);
    }

    i32 begin = p->pos;
    ARENA_NEW(p->a, NodeStr, node) {
        .str = out,
        .escaped = true,
    };
    next(p);
    node->base = base(p, begin);
    return (NodeExpr){ .type = NStr, .str = node };
}

static NodeExpr doubleQuote(parser *p, bool isDecl) {
    _TRACE(p);
    i32 begin = p->pos;
    Lexem left = expectSymbol(p, S("\""));
    assert(left.type != LNull);

    ARENA_NEW(p->a, NodeQuotedStr, out) {
        .left = left,
    };

    NodeExprs tmp = {};
    defer { free(tmp.a); }

    while (!eof(p)) {
        i32 itemBegin = p->pos;
        if (lexemType(p, LQuote)) {
            ARENA_NEW(p->a, NodeStr, str) {
                .str = curFull(p)
            };
            next(p);
            str->base = base(p, itemBegin);
            APPEND(tmp, NodeStrToExpr(str));
            continue;
        }
        if (lexemType(p, LEscaped)) {
            APPEND(tmp, escapeSequence(p));
            continue;
        }
        if (lexemText(p, S("\""))) {
            break;
        }

        if (lexemText(p, S("$"))) {
            ARENA_NEW(p->a, NodeVar, var) {
                .dollar = expectSymbol(p, S("$")),
            };
            if (cur(p).type != LWord) {
                errorf(p, "expected variable name after '$'");
                continue;
            }
            var->name = curText(p);
            next(p);
            var->base = base(p, itemBegin);
            APPEND(tmp, NodeVarToExpr(var));
            continue;
        }

        Lexem left = expectSymbol(p, S("{"));
        if (left.type == LNull) {
            errorf(p, "unexpected symbol inside double quotes");
            p->pos++;
            continue;
        }

        if (isCommand(p)) {
            if (isDecl == true) {
                errorf(p, "Can't use commands inside pattern matching");
            }
            ARENA_NEW(p->a, NodeInlineCmd, cmd) {
                .left = left,
                .cmd = command(p),
            };
            cmd->right = expectSymbol(p, S("}")),
            cmd->base = base(p, itemBegin);
            if (cmd->right.type == LNull) {
                errorf(p, "Closing '}' for the interpolation command is not found");
            }
            APPEND(tmp, NodeInlineCmdToExpr(cmd));
        } else {
            ARENA_NEW(p->a, NodeInlineExpr, expr) {
                .left = left,
                .expr = isDecl ? declaration(p) : expression(p),
            };

            expr->right = expectSymbol(p, S("}"));
            expr->base = base(p, itemBegin);
            if (expr->right.type == LNull) {
                errorf(p, "Interpolation is not properly closed with }");
            }

            APPEND(tmp, NodeInlineExprToExpr(expr));
        }
    }

    out->right = expectSymbol(p, S("\""));
    out->base = base(p, begin);
    if (out->right.type == LNull) {
        errorf(p, "Double quote string is not closed");
    }

    out->parts = ARENA_COPY_SLICE(p->a, NodeExprs, tmp);
    return NodeQuotedStrToExpr(out);
}

static NodeExpr angleQuote(parser *p, bool isDecl) {
    _TRACE(p);
    NOT_IMPLEMENTED();
    return (NodeExpr){0};
}

static NodeSelector fieldOrPath(parser *p) {
    _TRACE(p);
    i32 oldPos = p->pos;
    Lexem dot = expectSymbol(p, S("."));
    assert(dot.type != LNull);

    if (eof(p) || curSpaced(p)) {
        goto err;
    }

    if (lexemType(p, LWord)) {
        ARENA_NEW(p->a, NodeField, out) {
            .dot   = dot,
            .name  = curText(p),
        };
        next(p);
        out->base = base(p, oldPos);
        return NodeFieldToSelector(out);
    } else if (lexemType(p, LSymbol) && lexemText(p, S("$"))) {
        NodeExpr var_ = var(p);
        ARENA_NEW(p->a, NodePathSel, out) {
            .base = base(p, oldPos),
            .dot  = dot,
            .path = *var_.var,
        };

        return NodePathSelToSelector(out);
    } else if (expectSymbol(p, S(".")).type) {
        backtrack(p, oldPos);
        return (NodeSelector){};
    }

err:
    errorf(p, "Expected field name or $variable directly after '.'");
    return (NodeSelector){};
}

static NodeSelector idxOrSlice(parser *p) {
    _TRACE(p);

    i32 begin = p->pos;
    Lexem left = expectSymbol(p, S("["));
    assert(left.type != LNull);

    Lexem right = expectSymbol(p, S("]"));
    if (right.type) {
        ARENA_NEW(p->a, NodeAppend, append) {
            .base = base(p, begin),
            .left = left,
            .right = right,
        };
        return NodeAppendToSelector(append);
    }

    NodeExpr first = {};
    if (!lexemText(p, S("."))) {
        first = expression(p);
    }

    NodeSelector out;

    Lexem dots[2];
    if (expectSymbols(p, S(".."), 2, dots)) {
        right = expectSymbol(p, S("]"));
        NodeExpr second = {};
        if (!right.type) {
            second = expression(p);
            right = expectSymbol(p, S("]"));
        }

        ARENA_NEW(p->a, NodeSlice, slice) {
            .begin = first,
            .end = second,
            .left = left,
            .right = right,
        };
        out = NodeSliceToSelector(slice);
    } else {
        right = expectSymbol(p, S("]"));
        ARENA_NEW(p->a, NodeIndex, index) {
            .left = left,
            .right = right,
            .index = first,
        };
        out = NodeIndexToSelector(index);
    }

    *out.base = base(p, begin);
    if (right.type == LNull) {
        errorf(p, "Closing ']' for the index expression is not found");
    }
    return out;
}

static NodeSelector colon(parser *p) {
    _TRACE(p);
    i32 begin = p->pos;
    Lexem col = expectSymbol(p, S(":"));
    assert(col.type != LNull);

    if (eof(p) || curSpaced(p) || !lexemType(p, LWord)) {
        errorf(p, "Expected format name directly after the ':' symbol");
        return (NodeSelector){};
    }

    ARENA_NEW(p->a, NodeColon, out) {
        .colon = col,
        .fmt = curText(p),
    };
    next(p);
    out->base = base(p, begin);
    return NodeColonToSelector(out);
}

static NodeSelector at(parser *p) {
    _TRACE(p);
    i32 begin = p->pos;
    Lexem at = expectSymbol(p, S("@"));
    assert(at.type != LNull);
    if (eof(p) || curSpaced(p) || !lexemType(p, LWord)) {
        errorf(p, "Expected format name directly after the '@' symbol");
        return (NodeSelector){};
    }

    ARENA_NEW(p->a, NodeAt, out) {
        .at = at,
        .fmt = curText(p),
    };
    next(p);
    out->base = base(p, begin);
    return NodeAtToSelector(out);
}

static NodeExpr primaryBase(parser *p, bool isDecl) {
    _TRACE(p);

    i32 begin = p->pos;
    if (isDecl && lexemText(p, S("_"))) {
        ARENA_NEW(p->a, NodeUnderscore, under) {
            .underscore = cur(p),
        };
        next(p);
        under->base = base(p, begin);
        return NodeUnderscoreToExpr(under);
    }

    if (lexemType(p, LWord) || lexemText(p, S("-")) || lexemText(p, S("+"))) {
        NodeExpr out = maybeWordExpr(p);
        if (out.type != NNull) {
            return out;
        }
        return maybeNumber(p);
    }

    if (!lexemType(p, LSymbol)) {
        return (NodeExpr){};
    }
    switch (StrNextRune(curText(p), NULL)) {
    default:   return (NodeExpr){};
    case  '$': return var(p);
    case  '{': return map(p, isDecl);
    case  '[': return list(p, isDecl);
    case  '(': return parens(p);
    case '\'': return singleQuote(p);
    case  '"': return doubleQuote(p, isDecl);
    case U'«': return angleQuote(p, isDecl);
    }
}

static NodeExpr maybePrimary(parser *p, bool isDecl) {
    _TRACE(p);
    NodeExpr expr = primaryBase(p, isDecl);
    if (!expr.type) {
        return (NodeExpr){};
    }

    NodeSelectors sels = {};
    while (!eof(p)) {
        if (curSpaced(p) || !lexemType(p, LSymbol)) {
            break;
        }
        NodeSelector s = {};
        switch (StrNextRune(curText(p), NULL)) {
        case ':': s = colon(p);       break;
        case '@': s = at(p);          break;
        case '[': s = idxOrSlice(p);  break;
        case '.': s = fieldOrPath(p); break;
        default:
        }
        if (!s.type) {
            break;
        }
        APPEND_ARENA(p->a, sels, s);
    }

    if (!sels.len) {
        return expr;
    }

    ARENA_NEW(p->a, NodeSel, out) {
        .base.range.begin = expr.base->range.begin,
        .base.range.end = LAST(sels).base->range.end,
        .expr = expr,
        .path = expr.type == NPath,
        .sels = sels,
    };
    return NodeSelToExpr(out);
}

static NodeExpr primary(parser *p, bool isDecl) {
    i32 pos = p->pos;
    CONSUME_ALL(p, LComment, LNewline, LIndent);

    NodeExpr expr = maybePrimary(p, isDecl);
    if (expr.type == NNull) {
        backtrack(p, pos);
        errorf(p, "Expected expression, but got something else");
    }

    return expr;
}

static NodeExpr declaration(parser *p) {
    _TRACE(p);

    i32 begin = p->pos;

    NodeExpr expr = {};
    if ('(' == StrNextRune(curText(p), NULL)) {
        expr = convert(p);
    } else {
        expr = primary(p, true);
    }

    Lexem elipsis[3];
    if (expectSymbols(p, S("..."), 3, elipsis)) {
        ARENA_NEW(p->a, NodeExpand, expand) {
            .base = base(p, begin),
            .expr = expr,
        };
        memcpy(expand->elipsis, elipsis, sizeof(elipsis));
        expr = NodeExpandToExpr(expand);
    }

    return expr;
}


static NodeExpr unary(parser *p) {
    _TRACE(p);

    i32 begin = p->pos;

    if (lexemText(p, S("!"))) {
        next(p);
        ARENA_NEW(p->a, NodeUnary, out) {
            .expr = unary(p),
            .op = ONot,
        };
        out->base = base(p, begin);
        return NodeUnaryToExpr(out);
    }
    if (lexemText(p, S("-")) && !isNumber(p)) {
        next(p);
        ARENA_NEW(p->a, NodeUnary, out) {
            .expr = unary(p),
            .op = OMinus,
        };
        out->base = base(p, begin);
        return NodeUnaryToExpr(out);
    }
    if (lexemText(p, S("+")) && !isNumber(p)) {
        next(p);
        ARENA_NEW(p->a, NodeUnary, out) {
            .expr = unary(p),
            .op = OPlus,
        };
        out->base = base(p, begin);
        return NodeUnaryToExpr(out);
    }

    return primary(p, false);
}

static i32 maybeOperator(parser *p, const OpDefs ops) {
    _TRACE(p);

    if (eof(p)) {
        return 0;
    }

    u32 oldPos = p->pos;

    Str text = curText(p);
    Lexem c = next(p);
    for (i32 i = 1; i < ops.len; i++) {
        OpDef op = IDX(ops, i);
        if (c.type != op.types[0] || !StrEqual(text, op.texts[0])) {
            continue;
        }

        switch (op.types[1]) {
        case LNull:
            return i;

        case LSymbol:
            if (curSpaced(p)) {
                break;
            }
            /* fallthrough */

        case LWord:
            if (expect(p, op.types[1], op.texts[1]).type) {
                return i;
            }
            break;

        default:
        }
    }

    backtrack(p, oldPos);
    return 0;
}

static NodeExpr binary(parser *p, i32 maxPrecedence) {
    _TRACEF(p, "%d", maxPrecedence);

    i32 begin = p->pos;
    NodeExpr left = unary(p);

    if (left.type == NNull) {
        return left;
    }

    while (!eof(p)) {
        if (hasPrefix(p, S("->"))) {
            return left;
        }

        u32 oldPos = p->pos;
        enum ExprOperator op = maybeOperator(p, ExprOps);
        if (op == ONull) {
            if (statementContinues(p)) {
                continue;
            }
            break;
        }
        i32 precedence = IDX(ExprOps, op).precedence;
        if (precedence <= maxPrecedence) {
            backtrack(p, oldPos);
            break;
        }

        NodeExpr right = binary(p, precedence);
        if (right.type == NNull && statementContinues(p)) {
            right = binary(p, precedence);
        }
        if (right.type == NNull) {
            errorf(p, "Can't find 2nd argument for the binary operator. Bad indentation?");
        }

        ARENA_NEW(p->a, NodeBinary, bin) {
            .base = base(p, begin),
            .left = left,
            .op = op,
            .right = right,
        };
        left = NodeBinaryToExpr(bin);
    }
    return left;
}

static NodeExpr expression(parser *p) {
    _TRACE(p);
    return binary(p, 0);
}

static bool isPrimaryCommandEnd(parser *p) {
    if (eof(p)) {
        return true;
    }

    switch (StrNextRune(curText(p), NULL)) {
    case ';': case '|': case  '&':
    case ')': case '}': case  ']':
    case '>': case '<':
        return true;
    }

    return false;
}

static NodeExpr bareword(parser *p) {
    _TRACE(p);
    NodeExprs parts = {};
    defer { free(parts.a); }

    bool hasX = false;

    i32 begin = p->pos;
    while (!isPrimaryCommandEnd(p)) {
        i32 partBegin = p->pos;
        i32 partLast = p->pos;
        while (!isPrimaryCommandEnd(p)) {
            if ((parts.len > 0 || partBegin < p->pos) && curSpaced(p)) {
                break;
            }
            if (lexemType(p, LNewline) || lexemType(p, LIndent)) {
                break;
            }
            if (isPrimaryInBareword(p)) {
                break;
            }
            bool isX = isXStr(p);
            hasX = hasX || isX;
            if (isX && p->pos != partBegin) {
                break;
            }

            partLast = p->pos;
            next(p);

            if (isX) {
                break;
            }
        }

        if (p->pos > partBegin) {
            ARENA_NEW(p->a, NodeStr, str) {
                .base = base(p, partBegin),
                .str = SUBSLICE(
                    p->src,
                    p->lexems.a[partBegin].begin,
                    p->lexems.a[partLast].end
                ),
            };
            APPEND(parts, NodeStrToExpr(str));
        }
        if (eof(p) || curSpaced(p) || isPrimaryCommandEnd(p)
            || lexemType(p, LNewline) || lexemType(p, LIndent)
        ) {
            break;
        }
        if (isPrimaryInBareword(p)) {
            NodeExpr primary = primaryBase(p, false);
            if (primary.type) {
                APPEND(parts, primary);
            }
        }
    }
    if (parts.len == 0) {
        return (NodeExpr){};
    }
    if (!hasX && parts.len == 1) {
        return parts.a[0];
    }

    ARENA_NEW(p->a, NodeWord, w) {
        .base = base(p, begin),
        .exprs = ARENA_COPY_SLICE(p->a, NodeExprs, parts),
    };
    return NodeWordToExpr(w);
}

static NodeExpr word(parser *p) {
    _TRACE(p);

    CONSUME_ALL(p, LComment);

    if (eof(p) || isPrimaryCommandEnd(p)) {
        return (NodeExpr){};
    }

    if (isBareword(p)) {
        return bareword(p);
    }

    i32 begin = p->pos;
    NodeExpr expr = primary(p, false);

    Lexem elipsis[3];
    if (expectSymbols(p, S("..."), 3, elipsis)) {
        ARENA_NEW(p->a, NodeExpand, expand) {
            .base = base(p, begin),
            .expr = expr,
        };
        memcpy(expand->elipsis, elipsis, sizeof(elipsis));
        expr = NodeExpandToExpr(expand);
    }

    return expr;
}

static NodeCmd execution(parser *p) {
    _TRACE(p);

    i32 begin = p->pos;
    i32 end = p->pos;

    NodeExprs words = {};
    for (;;) {
        i32 current = p->pos;
        NodeExpr expr = word(p);
        if (!expr.type) {
            // check if next line has an indent, and if it has, continue parsing
            // this expression
            if (statementContinues(p)) {
                continue;
            }
            end = p->pos;

            // check if we're at the end of line
            if (lexemType(p, LNewline)) {
                next(p);
            }
            break;
        }
        if (words.len > 0 && LAST(words).base->range.end == expr.base->range.begin) {
            PUSH(i32, p->pos) = current;
            errorf(p, "expressions should be separated by space");
        }

        if (expr.type == NNum) {
            expr.num->mustMatchFormat = true;
        }

        APPEND_ARENA(p->a, words, expr);
    }

    if (words.len == 0) {
        errorf(p, "empty command");
        return (NodeCmd){};
    }

    ARENA_NEW(p->a, NodeExec, out) {
        .words = words,
    };

    PUSH(i32, p->pos) = end;
    out->base = base(p, begin);
    return NodeExecToCmd(out);
}

static NodeCmd maybeBlockOrArrow(parser *p) {
    _TRACE(p);

    i32 begin = p->pos;

    if (lexemText(p, S("{"))) {
        ARENA_NEW(p->a, NodeBlock, out) {
            .left = expectSymbol(p, S("{")),
        };
        out->stmts = statements(p);
        out->right = expectSymbol(p, S("}"));
        out->base = base(p, begin);
        if (out->right.type == LNull) {
            errorf(p, "Can't find ending bracket for the block");
        }

        return NodeBlockToCmd(out);
    }

    if (expectSymbols(p, S("->"), 0, NULL)) {
        stayIndented(p);

        NodeCmd  cmd = {};
        NodeExpr expr = {};
        if (isCommand(p)) {
            cmd = primaryCommand(p);
        } else {
            expr = expression(p);
        }
        if (!cmd.type && !expr.type) {
            errorf(p, "no expression or command after ->");
        }
        ARENA_NEW(p->a, NodeArrow, out) {
            .base = base(p, begin),
            .cmd = cmd,
            .expr = expr,
        };
        return NodeArrowToCmd(out);
    }

    return (NodeCmd){};
}

static NodeCmd block(parser *p) {
    _TRACE(p);

    NodeCmd b = maybeBlockOrArrow(p);
    if (!b.type) {
        errorf(p, "Expected block '{ ... }', but got something else");
    }
    return b;
}

// <chain> = ø
//         | if <expr> <chain>
//         | { <block> }
//         | -> <command>
//         | -> <expr>
//         | [pass]
static NodeCmd forChain(parser *p) {
    _TRACE(p);

    stayIndented(p);

    i32 begin = p->pos;
    Lexem if_ = expect(p, LWord, S("if"));
    if (if_.type != LNull) {
        ARENA_NEW(p->a, NodeForIf, out) {
            .cond = expression(p)
        };
        out->chain = forChain(p);
        out->base = base(p, begin);
        return NodeForIfToCmd(out);
    }

    NodeCmd block = maybeBlockOrArrow(p);
    if (block.type != NNull) {
        return block;
    }

    if (lexemText(p, S("pass"))) {
        next(p);
    }
    return (NodeCmd){};
}

static NodeCmd while_(parser *p) {
    _TRACE(p);
    i32 begin = p->pos;
    expect(p, LWord, S("while"));

    ARENA_NEW(p->a, NodeWhile, out) {
        .cond = expression(p),
    };
    out->body = block(p);
    out->base = base(p, begin);
    return NodeWhileToCmd(out);
}

// <for> = for [<decl>] [in <expr>] <chain>
static NodeCmd for_(parser *p) {
    _TRACE(p);
    i32 begin = p->pos;
    expect(p, LWord, S("for"));

    ARENA_NEW(p->a, NodeFor, out) {
        .vars[0] = declaration(p),
    };
    if (out->vars[0].type != NNull) {
        Lexem comma = expectSymbol(p, S(","));
        if (comma.type != LNull) {
            out->vars[1] = declaration(p);
        }
    }

    stayIndented(p);
    Lexem in = expect(p, LWord, S("in"));
    if (in.type != LNull) {
        out->iterator = expression(p);
    }

    out->chain = forChain(p);
    out->base = base(p, begin);
    return NodeForToCmd(out);
}

static NodeCmd if_(parser *p) {
    _TRACE(p);
    i32 begin = p->pos;
    ARENA_NEW(p->a, NodeIf, out) {};

    out->if_ = expect(p, LWord, S("if"));
    out->cond = expression(p);
    out->then = block(p);

    out->else_ = expect(p, LWord, S("else"));
    if (out->else_.type) {
        if (lexemText(p, S("if"))) {
            out->otherwise = if_(p);
        } else if (lexemText(p, S("for"))) {
            out->otherwise = for_(p);
        } else {
            out->otherwise = block(p);
        }
    }
    out->base = base(p, begin);
    return NodeIfToCmd(out);
}

static NodeCmd primaryCommand(parser *p) {
    _TRACE(p);

    i32 begin = p->pos;
    if (lexemText(p, S(">"))) {
        if (!expectSymbols(p, S(">>"), 0, NULL)) {
            errorf(p, "Use double '>>' to forward input to the command");
            return (NodeCmd){};
        }
        ARENA_NEW(p->a, NodeForward, fwd) {
            .cmd = primaryCommand(p),
        };
        fwd->base = base(p, begin);
        return NodeForwardToCmd(fwd);
    }

    NodeCmd out = {};
    if (lexemText(p, S("if"))) {
        out = if_(p);
    } else if (lexemText(p, S("for"))) {
        out = for_(p);
    } else if (lexemText(p, S("while"))) {
        out = while_(p);
    } else {
        out = execution(p);
    }
    return out;
}

static NodeCmd unaryCommand(parser *p) {
    _TRACE(p);

    i32 begin = p->pos;
    NodeCmd out = primaryCommand(p);
    if (!out.type) {
        return out;
    }

    stayIndented(p);
    Lexem redir = expectSymbol(p, S("<"));
    if (redir.type) {
        ARENA_NEW(p->a, NodeRedirect, r) {
            .cmd = out,
            .direction = NRFrom,
            .arrow = redir,
            .file = word(p),
        };
        if (r->file.type == NNull) {
            errorf(p, "no filename provided");
        }
        r->base = base(p, begin);
        out = NodeRedirectToCmd(r);
    }

    stayIndented(p);
    redir = expectSymbol(p, S(">"));
    if (redir.type) {
        auto direction = NRTo;
        redir = expectSymbol(p, S(">"));
        if (redir.type) {
            direction = NRAppend;
        }
        ARENA_NEW(p->a, NodeRedirect, r) {
            .cmd = out,
            .direction = direction,
            .arrow = redir,
            .file = word(p),
        };
        if (r->file.type == NNull) {
            errorf(p, "no filename provided");
        }
        r->base = base(p, begin);
        out = NodeRedirectToCmd(r);
    }
    return out;
}

static NodeCmd binaryCommand(parser *p, i32 maxPrecedence) {
    _TRACEF(p, "%d", maxPrecedence);

    i32 begin = p->pos;
    NodeCmd left = unaryCommand(p);

    while (!eof(p)) {
        u32 oldPos = p->pos;
        enum CmdOperator op = maybeOperator(p, CmdOps);
        if (op == 0) {
            if (statementContinues(p)) {
                continue;
            }
            return left;
        }
        i32 precedence = IDX(CmdOps, op).precedence;
        if (precedence <= maxPrecedence) {
            backtrack(p, oldPos);
            break;
        }
        Lexem opLexems[2] = {};
        for (i32 i = oldPos; i < p->pos; i++) {
            opLexems[i - oldPos] = p->lexems.a[i];
        }

        CONSUME_ALL(p, LNewline, LIndent);

        NodeCmd right = binaryCommand(p, precedence + 1);
        if (right.type == NNull && statementContinues(p)) {
            right = binaryCommand(p, precedence + 1);
        }
        if (right.type == NNull) {
            errorf(p, "Can't find 2nd command. Bad indentation?");
        }

        // TODO: it's a binary op, not pipe
        ARENA_NEW(p->a, NodeBinCmd, pipe) {
            .base = base(p, begin),
            .left = left,
            .op = op,
            .opLexems[0] = opLexems[0],
            .opLexems[1] = opLexems[1],
            .right = right,
        };
        if (pipe->right.type == NNull) {
            errorf(p, "Got pipe symbol '|' but no right command");
        }

        left = NodeBinCmdToCmd(pipe);
    }
    return left;
}

static bool isArgDeclaration(parser *p) {
    rune c = StrNextRune(curText(p), NULL);
    return c == '_'
        || c == '('
        || c == '$';
}


static bool isExpression(parser *p) {
    if (eof(p)) {
        return false;
    }
    if (isNumber(p)) {
        return true;
    }

    rune c = StrNextRune(curText(p), NULL);
    if (lexemType(p, LWord)) {
        return lexemText(p, S("false"))
            || lexemText(p, S("true"))
            || lexemText(p, S("null"));
    }
    if (!lexemType(p, LSymbol)) {
        return false;
    }

    switch (c) {
    case '$':
    case '"':
    case '\'':
    case '(':
    case '{':
    case '[':
    case '-':
    case '+':
    case '!':
        return true;
    }
    return false;
}

static bool isPrimaryInBareword(parser *p) {
    if (eof(p)) {
        return false;
    }
    rune c = StrNextRune(curText(p), NULL);
    switch (c) {
    case '$':
    case '"':
    case '\'':
    case '(':
    case '{':
    case '[':
        return true;
    }
    return false;
}

static bool isNumber(parser *p) {
    if (eof(p)) {
        return false;
    }
    rune c = StrNextRune(curText(p), NULL);
    if ((c == '-' || c == '+') && peekFull(p).len) {
        c = StrNextRune(peekFull(p), NULL);
    }
    return isdigit(c);
}

static bool isXStr(parser *p) {
    if (eof(p)) {
        return false;
    }
    rune c = StrNextRune(curText(p), NULL);
    return c == '~' || c == '*';
}

static bool isBareword(parser *p) {
    if (eof(p)) {
        return false;
    }
    rune c = StrNextRune(curText(p), NULL);
    if (c == '!') {
        return true;
    }
    if (c == '-' || c == '+') {
        return !isNumber(p);
    }
    return !isExpression(p);
}

static bool isDeclaration(parser *p) {
    if (eof(p)) {
        return false;
    }
    if (lexemText(p, S("_"))) {
        return true;
    }
    return !isBareword(p);
}

static bool isCommand(parser *p) {
    if (eof(p)) {
        return false;
    }

    return !isDeclaration(p);
}

static NodeCmd command(parser *p) {
    _TRACE(p);
    return binaryCommand(p, 0);
}

static NodeStmt assignment(parser *p) {
    _TRACE(p);

    i32 begin = p->pos;
    ARENA_NEW(p->a, NodeAssign, out) {};

    // left part
    for (;;) {
        NodeExpr expr = declaration(p);
        if (!expr.type) {
            break;
        }
        APPEND_ARENA(p->a, out->left, expr);

        Lexem comma = expectSymbol(p, S(","));
        if (!comma.type) {
            break;
        }
        APPEND_ARENA(p->a, out->leftCommas, comma);
    }
    if (out->left.len == 0) {
        errorf(p, "assignment has no left hand side");
        return (NodeStmt){};
    }

    // '=' | ':=' | '+=' ...
    i32 offset = 0;
    if (expectSymbols(p, S(":"), 1, out->signs)) {
        out->isDeclare = true;
        offset = 1;
    } else for (i32 i = 1; i < AssignOps.len; i++) {
        OpDef op = IDX(AssignOps, i);
        if (op.text.len == 0) {
            continue;
        }
        if (expectSymbols(p, op.text, 2, out->signs)) {
            offset = op.text.len;
            out->op = i;
            break;
        }
    }

    // equality sign
    bool spaced = curSpaced(p);
    Lexem eq = expectSymbol(p, S("="));
    if (!eq.type) {
        out->base = base(p, begin);

        errorf(p, "assignment expects '=' after left hand side");
        return NodeAssignToStmt(out);
    }
    if (offset && spaced) {
        errorf(p, "there should be no space before '='");
    }
    out->signs[offset] = eq;

    // right part
    if (isCommand(p)) {
        out->rightCmd = command(p);
        out->base = base(p, begin);
        return NodeAssignToStmt(out);
    }

    for (;;) {
        NodeExpr expr = expression(p);
        if (!expr.type) {
            break;
        }
        APPEND_ARENA(p->a, out->right, expr);

        Lexem comma = expectSymbol(p, S(","));
        if (!comma.type) {
            break;
        }
        APPEND_ARENA(p->a, out->rightCommas, comma);
    }

    out->base = base(p, begin);
    return NodeAssignToStmt(out);
}

static NodeOpt *opt(parser *p) {
    _TRACE(p);
    u32 oldPos = p->pos;
    if (expectSymbols(p, S("--"), 0, NULL)) {
        if (cur(p).type != LWord || curSpaced(p)) {
            backtrack(p, oldPos);
            return NULL;
        }
    }
    backtrack(p, oldPos);

    ARENA_NEW(p->a, NodeOpt, out) {};

    for (;;) {
        u32 begin = cur(p).begin;
        Lexem first = expectSymbol(p, S("-"));
        if (!first.type) {
            errorf(p, "option should start with -");
            break;
        }
        if (curSpaced(p)) {
            errorf(p, "there can be no space between - and option name");
            break;
        }
        Lexem second = expectSymbol(p, S("-"));
        u32 end = cur(p).end;
        if (second.type) {
            // we've got a long option
            while (!curSpaced(p)) {
                if (cur(p).type == LWord) {
                    // nop
                } else if (cur(p).type != LSymbol) {
                    errorf(p, "bad symbol in option name");
                } else if (lexemText(p, S("-"))) {
                    // nop
                } else {
                    break;
                }
                end = cur(p).end;
                next(p);
                continue;
            }
        } else {
            if (cur(p).type != LWord || curText(p).len != 1) {
                errorf(p, "small option name must be a latin letter");
            } else if (isdigit(IDX(curText(p), 0))) {
                errorf(p, "option name can't be a digit");
            }
            next(p);
        }
        APPEND_ARENA(p->a, out->keys, StrSlice(p->src, begin, end));
        if (!curSpaced(p) && expectSymbol(p, S("|")).type) {
            continue;
        }
        break;
    }

    if (curSpaced(p)) {
    } else {
        Lexem equal = expectSymbol(p, S("="));
        if (!equal.type) {
            errorf(p, "unexpected symbol inside an option");
            return NULL;
        }
    }

    out->var = declaration(p);
    out->base = base(p, oldPos);
    out->doc = commentAfter(p, p->pos-1);
    return out;
}

static NodeArg *arg(parser *p) {
    _TRACE(p);

    if (!isArgDeclaration(p)) {
        return NULL;
    }

    i32 begin = p->pos;
    ARENA_NEW(p->a, NodeArg, out) {
        .var = declaration(p),
    };
    if (!out->var.type) {
        return NULL;
    }

    if (expectSymbols(p, S("?"), 3, out->prefix)) {
        out->optional = true;
        if (out->var.type == NExpand) {
            errorf(p, "can't be both variadic and optional");
        }
    }
    out->base = base(p, begin);
    out->doc = commentAfter(p, p->pos);
    return out;
}

static NodeArgGroup *argGroup(parser *p) {
    _TRACE(p);

    i32 begin = p->pos;

    NodeArgs args = {};
    defer { free(args.a); };
    for (;;) {
        CONSUME_ALL(p, LComment, LNewline, LIndent);
        NodeArg *arg_ = arg(p);
        if (arg_) {
            APPEND(args, arg_);
        } else {
            break;
        }
    }

    ARENA_NEW(p->a, NodeArgGroup, group) {
        .base = base(p, begin),
        .args = ARENA_COPY_SLICE(p->a, NodeArgs, args),
    };

    return group;
}

static Str funcName(parser *p) {
    _TRACE(p);

    rune r = StrNextRune(curText(p), NULL);
    if (!RuneIsLetter(r)) {
        errorf(p, "function name should start with a letter");
    }

    i32 begin = p->pos;
    i32 last;
    do {
        last = p->pos;
        next(p);
    } while (!curSpaced(p));

    Str name = SUBSLICE(
        p->src,
        p->lexems.a[begin].begin,
        p->lexems.a[last].end
    );

    return name;
}

static NodeFunc *func(parser *p) {
    _TRACE(p);

    i32 begin = p->pos;
    expect(p, LWord, S("fn"));

    ARENA_NEW(p->a, NodeFunc, f) {
        .doc = commentBefore(p, begin),
    };

    while (lexemType(p, LWord)) {
        APPEND_ARENA(p->a, f->names, funcName(p));
    }
    f->header = base(p, begin).range;

    if (f->names.len == 0) {
        errorf(p, "function must have a name");
    }

    for (;;) {
        CONSUME_ALL(p, LComment, LNewline, LIndent);
        if (!lexemText(p, S("-"))) {
            break;
        }
        NodeOpt *opt_ = opt(p);
        if (!opt_) {
            break;
        }
        APPEND_ARENA(p->a, f->opts, opt_);
    }

    for (;;) {
        NodeArgGroup *group = argGroup(p);
        if (group) {
            APPEND_ARENA(p->a, f->groups, group);
        } else {
            break;
        }

        i32 pos = p->pos;
        if (!expectSymbols(p, S("--"), 2, group->delim)) {
            break;
        }
        if (!curSpaced(p)) {
            backtrack(p, pos);
            group->delim[0] = (Lexem){};
            group->delim[1] = (Lexem){};
            break;
        }
    }
    f->body = block(p);
    f->base = base(p, begin);
    return f;
}

static NodeStmt import(parser *p) {
    _TRACE(p);

    i32 begin = p->pos;
    ARENA_NEW(p->a, NodeImport, out) {
        .import = expect(p, LWord, S("import")),
    };

    if (cur(p).type == LWord) {
        out->name = curText(p);
        next(p);
    } else {
        errorf(p, "import needs an unquoted name");
    }
    out->base = base(p, begin);
    return NodeImportToStmt(out);
}

static NodeStmt maybeStatement(parser *p) {
    _TRACE(p);

    CONSUME_ALL(p, LComment, LNewline, LIndent);

    Str indent = {};
    if (p->pos > 0) {
        Lexem prev = p->lexems.a[p->pos-1];
        if (prev.type == LIndent) {
            indent = StrSlice(p->src, prev.begin, prev.end);
        }
    }
    PUSH(Str, p->currentStatementIndent) = indent;

    NodeStmt stmt = {};
    if (eof(p) || lexemText(p, S("}")) || lexemText(p, S(")"))) {
        return (NodeStmt){};
    } else if (lexemText(p, S("import"))) {
        stmt = import(p);
    } else if (lexemText(p, S("fn"))) {
        stmt = NodeFuncToStmt(func(p));
    } else if (isCommand(p)) {
        NodeCmd cmd = command(p);
        if (cmd.type == 0) {
            return (NodeStmt){0};
        }

        ARENA_NEW(p->a, NodeCmdStmt, out) {
            .base.range = cmd.base->range,
            .cmd = cmd
        };
        stmt = NodeCmdStmtToStmt(out);
    } else if (isDeclaration(p)) {
        stmt = assignment(p);
    } else {
        errorf(p, "can't start a statement with %+q", curText(p));
    }

    CONSUME_ALL(p, LComment);

    if (stmt.type) {
        Lexem terminator = expectSymbol(p, S(";"));
        if (terminator.type) {
        } else if (lexemType(p, LNewline)) {
        } else if (lexemType(p, LIndent)) {
        } else if (eof(p) ) {
        } else if (lexemText(p, S("}"))) {
        } else {
            errorf(p, "the statement is expected to end with ';' or a new line");
        }
    }

    return stmt;
}

static NodeStmts statements(parser *p) {
    _TRACE(p);

    NodeStmts stmts = {};
    defer { free(stmts.a); };

    while (!eof(p)) {
        NodeStmt s = maybeStatement(p);
        if (s.type == 0) {
            break;
        }

        APPEND(stmts, s);
    }

    if (stmts.len == 0) {
        return (NodeStmts){};
    }

    return (NodeStmts){
        .a = ARENA_COPY_N(p->a, stmts.a, stmts.len),
        .len = stmts.len,
    };
}

static NodeFile *file(parser *p) {
    _TRACE(p);

    CONSUME_ALL(p, LComment, LNewline, LIndent);

    i32 begin = p->pos;
    CommentGroup *doc = NULL;
    assert(p->commentPos == 0);
    if (p->comments.len > 0 && (eof(p)
        || p->comments.a[0].range.end <= p->offset + p->lexems.a[begin].space
    )) {
        doc = &p->comments.a[0];
        p->commentPos = 1;
    }
    NodeStmts stmts = statements(p);

    ARENA_NEW(p->a, NodeFile, out) {
        .base = base(p, begin),
        .doc = doc,
        .stmts = stmts,
    };

    return out;
}

static CommentGroups joinComments(
    Arena *a, Str in, SourcePos offset, Lexems lexems
) {
    // preprocess all comments and store them in one big array in an arena,
    // so that later we can reference its slices without extra allocations
    Strs tmp = {};
    Lexems comments = {};
    defer {
        free(tmp.a);
        free(comments.a);
    }
    for (i32 i = 0; i < lexems.len; i++) {
        Lexem l = lexems.a[i];
        if (l.type != LComment) {
            continue;
        }
        Str line = SUBSLICE(in, l.begin, l.end);
        if (StrHasPrefix(line, S("!"))) {
            continue;
        }
        if (StrHasPrefix(line, S(" "))) {
            line = SHIFT(line, 1);
        }
        APPEND(tmp, StrTrimSpacesRight(line));
        APPEND(comments, l);
    }
    Strs texts = ARENA_COPY_SLICE(a, Strs, tmp);

    CommentGroups result = {};
    defer { free(result.a); }
    for (i32 i = 0; i < comments.len; ) {
        i32 j = i + 1;
        for (; j < comments.len; j++) {
            Str inbetween = SUBSLICE(
                in, comments.a[j-1].end, comments.a[j].space
            );

            // drop leading \r and \n
            if (StrHasPrefix(inbetween, S("\r"))) {
                inbetween = SHIFT(inbetween, 1);
            }
            if (StrHasPrefix(inbetween, S("\n"))) {
                inbetween = SHIFT(inbetween, 1);
            }

            // extra line breaks a comment group
            if (StrIndexByte(inbetween, '\n') != -1) {
                break;
            }

            // symbols other than space also break a comment group
            if (StrTrimSpacesRight(inbetween).len > 0) {
                break;
            }
        }

        CommentGroup group = {
            .range = {
                offset + comments.a[i].space,
                offset + comments.a[j-1].end
            },
            .text = SUBSLICE(texts, i, j)
        };
        APPEND(result, group);
        i = j;
    }
    return ARENA_COPY_SLICE(a, CommentGroups, result);
}


static void preprocess(parser *p) {
    p->comments = joinComments(p->a, p->src, p->offset, p->lexems);

    // filter out comments and empty lines inplace
    Lexems filtered = { p->lexems.a, 0, p->lexems.cap };
    for (i32 i = 0; i < p->lexems.len; ) {
        enum Lex prev = filtered.len > 0 ? LAST(filtered).type : LNewline;
        Lexem cur = p->lexems.a[i];
        if (cur.type == LNewline && prev == LIndent) {
            filtered.len--;
            i++;
        } else if (cur.type == LNewline && prev == LNewline) {
            i++;
        } else if (cur.type == LComment) {
            i++;
        } else {
            APPEND_LOCAL(filtered, cur);
            i++;
        }
    }
    p->lexems = filtered;
}

NodeFile *SyParse(
    Arena *a, Str src, Lexems lexems, SourcePos offset, SourceErrors *fe
) {
    parser p = {
        .a = a,
        .src = src,
        .lexems = lexems,
        .errs = *fe,
        .offset = offset
    };
    preprocess(&p);
    NodeFile *out = file(&p);
    if (!eof(&p)) {
        errorf(&p, "unknown trailing symbols");
    }
    *fe = p.errs;
    return out;
}

// wrap a provided expression into `put <expr>` to enable REPL
static NodeStmt wrapExpr(Arena *a, NodeExpr expr) {
    NodeExprs words = ARENA_MAKE_SLICE(a, NodeExprs, 2, 2);
    ARENA_NEW(a, NodeStr, put) {
        .base.range = expr.base->range,
        .str = S("put"),
    };
    words.a[0] = NodeStrToExpr(put);
    words.a[1] = expr;

    ARENA_NEW(a, NodeExec, exec) {
        .base.range = expr.base->range,
        .words = words,
    };
    ARENA_NEW(a, NodeCmdStmt, stmt) {
        .base.range = expr.base->range,
        .cmd = NodeExecToCmd(exec),
    };
    return NodeCmdStmtToStmt(stmt);
}

NodeStmts SyREPLParse(
    Arena *a, Str src, Lexems lexems, SourcePos offset, SourceErrors *fe
) {
    parser p = {
        .a = a,
        .src = src,
        .lexems = lexems,
        .errs = *fe,
        .offset = offset
    };
    preprocess(&p);

    if (isExpression(&p)) {
        NodeExpr expr = expression(&p);
        if (expr.type && p.errs.len == 0 && eof(&p)) {
            NodeStmts out = ARENA_MAKE_SLICE(a, NodeStmts, 1, 1);
            out.a[0] = wrapExpr(a, expr);
            return out;
        }
        for (i32 i = 0; i < p.errs.len; i++) {
            free(p.errs.a[i]);
        }
        // reset parser
        p.errs.len = 0; // reuse an array
        p.pos = 0;
        p.currentStatementIndent = EmptyStr;
        p.traceDepth = 0;
    }

    NodeStmts out = statements(&p);
    if (!eof(&p)) {
        errorf(&p, "unknown trailing symbols");
    }
    *fe = p.errs;
    return out;
}

