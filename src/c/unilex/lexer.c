// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "unilex/lexer.h"

#include <stdarg.h>
#include <string.h>
#include <wctype.h>

#include "core/fmt.h"
#include "core/strbuf.h"
#include "core/defer.h"
#include "core/reflection.h"
#include "core/unicode.h"

char *LexTypes[LEnd] = {
    [LNull]    = "null",
    [LSymbol]  = "symbol",
    [LWord]    = "word",
    [LNewline] = "newline",
    [LIndent]  = "indent",
    [LQuote]   = "quote",
    [LEscaped] = "escaped",
    [LComment] = "comment",
};

enum error : i16 {
    ENone,
    EQuoteNotClosed,
    EEscape,
    EHexDigit,
    EInterpolation,
    EMax
};

typedef struct {
    Arena *arena;

    Str in;
    Lexems out;
    SourceErrors *errs;

    Lexem built;

    rune cur;
    isize endCur;

    SourcePos offset;

    // special handling for expressions inside string interpolation
    bool insideInterpolation;
    i32 curlyBraceBalance;
    i32 angleQuoteBalance;
} lexer;

Error LexemFormat(SrcLexem sl, struct Format fmt, Writer w) {
    return FPrintf(
        w,
        "%zs(%d, `%s`)",
        LexTypes[sl.lexem.type],
        sl.lexem.begin - sl.lexem.space,
        StrSlice(sl.src, sl.lexem.begin, sl.lexem.end)
    );
}

Error lexemFormat(void *self, struct Format fmt, Writer w) {
    Lexem *l = self;
    return FPrintf(
        w, "%zs(%d %d %d):%d",
        LexTypes[l->type],
        l->space, l->begin, l->end,
        l->line
    );
}

Error srcLexemFormat(void *self, struct Format fmt, Writer w) {
    SrcLexem *sl = self;
    return LexemFormat(*sl, fmt, w);
}

TYPE_INFO(Lexem, .Format = lexemFormat);
TYPE_INFO(SrcLexem, .Format = srcLexemFormat);

// This follows the Rob Pike's idea for the golang lexer: the lexer is split
// into multiple states, each state is implemented as a function that in turn
// returns the next state. In Go a function type would be declared as
// 
//     type next func (l *lexer) next
//
// ALAS, in C it's apparently not possible to make a recursive function type,
// unless you're doing a trick like that:
typedef struct next {
    struct next (*func)(lexer *l);
} next;

static next stateMain(lexer *l);

static void spin(lexer *l, next state) {
    while (state.func != 0) {
        state = state.func(l);
    }
}

Lexems Lexer(Arena *a, Str in, SourcePos offset, SourceErrors *errs) {
    lexer l = {
        .arena = a,
        .in = in,
        .built.line = 1,
        .offset = offset,
        .errs = errs,
    };

    spin(&l, (next){stateMain});
    Lexems out = ARENA_COPY_SLICE(a, Lexems, l.out);
    free(l.out.a);
    return out;
}

static rune cur(lexer *l) {
    assert(l != 0);
    if (l->built.end == l->in.len) return EOF;
    if (l->cur > 0) return l->cur;
    isize pos = l->built.end;
    l->cur = StrNextRune(l->in, &pos);
    l->endCur = pos;
    return l->cur;
}

static void emit(lexer *l, enum Lex type) {
    Lexem lexem = {
        .type  = type,
        .space = l->built.space,
        .begin = l->built.begin,
        .end   = l->built.end,
        .line  = l->built.line,
    };
    APPEND(l->out, lexem);

    if (lexem.end > lexem.space && l->in.a[lexem.end-1] == '\n') {
        l->built.line++;
    }

    l->built.space = l->built.end;
    l->built.begin = l->built.end;
}

static void emitLoaded(lexer *l, enum Lex type) {
    if (l->built.end > l->built.begin) {
        emit(l, type);
    }
}

// addSpace adds the current rune as a space to the currently built lexem
static void addSpace(lexer *l) {
    assert(l->built.begin == l->built.end);
    l->built.begin = l->endCur;
    l->built.end   = l->endCur;
    l->cur = 0;
}

static void add(lexer *l) {
    l->built.end = l->endCur;
    l->cur = 0;
}

static u32 addN(lexer *l, bool cond(rune r), u32 n) {
    for (u32 i = 0; i < n; i++) {
        if (!cond(cur(l))) {
            return i;
        }
        add(l);
    }
    return n;
}

static void error(lexer *l, Str msg) {
    struct {
        struct SourceError err;
        char msg[];
    } *err = malloc(sizeof(*err) + ROUNDUP(16, msg.len));

    memcpy(err->msg, msg.a, msg.len);
    err->err = (struct SourceError){
        .range.begin = l->offset + l->built.begin,
        .range.end = l->offset + l->built.end,
        .msg = { err->msg, msg.len },
    };
    APPEND((*l->errs), &err->err);
}

static void errorf(lexer *l, const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    error(l, InplaceStr(buf));
}

static next stateComment(lexer *l);
static next stateIndent(lexer *l);
static next stateSingleQuote(lexer *l);
static next stateDoubleQuote(lexer *l);
static next stateDoubleQuoteExpr(lexer *l);
static next stateAngleQuote(lexer *l);
static next stateWord(lexer *l);

static next stateMain(lexer *l) {
    rune c = cur(l);
    switch (c) {
    case EOF:
        if (l->built.space < l->built.begin) {
            emit(l, LNewline);
        }
        return (next){0};
    case '\n':
        if (l->insideInterpolation) {
            return (next){0};
        }
        addSpace(l);
        emit(l, LNewline);
        return (next){stateIndent};
    case ' ': case '\t':
        addSpace(l);
        return (next){stateMain};
    case '#':
        add(l);
        return (next){stateComment};
    case '+': case '-': case '*': case '/': case '?': case '%': 
    case '!': case '=': case '>': case '<': case '^': case '&':
    case '.': case ',': case ':': case ';': case '$': case '|':
    case '[': case ']': case '(': case ')':
    case '@': case '~': case '\\':
        add(l);
        emit(l, LSymbol);
        return (next){stateMain};
    case '{': case '}':
        add(l);
        emit(l, LSymbol);
        if (l->insideInterpolation) {
            l->curlyBraceBalance += c == '{' ? +1 : -1;
            if (l->curlyBraceBalance == 0) {
                return (next){0};
            }
        }
        return (next){stateMain};
    case '\'':
        add(l);
        emit(l, LSymbol);
        return (next){stateSingleQuote};
    case '"':
        add(l);
        emit(l, LSymbol);
        return (next){stateDoubleQuote};
    case U'«':
        add(l);
        emit(l, LSymbol);
        l->angleQuoteBalance++;
        return (next){stateAngleQuote};
    case U'»':
        add(l);
        emit(l, LSymbol);
        errorf(l, "Mismatched » symbol");
        return (next){stateMain};
    default: // TODO: proper unicode support
        add(l);
        return (next){stateWord};
    }
    return (next){0};
}

static next stateComment(lexer *l) {
    rune c = cur(l);
    while (c != EOF && c != '\n') {
        add(l);
        c = cur(l);
    }
    emit(l, LComment);
    return (next){stateMain};
}

static next stateIndent(lexer *l) {
    rune c = cur(l);
    while (c == ' ' || c == '\t') {
        add(l);
        c = cur(l);
    }
    emit(l, LIndent);
    return (next){stateMain};
}

static bool isLetter(rune c) {
    switch (c) {
    case 'A' ... 'Z':
    case 'a' ... 'z':
    case '0' ... '9':
    case '_':
        return true;

    default:
        return RuneNotSeparator(c);
    }
}

static next stateWord(lexer *l) {
    while (true) {
        rune c = cur(l);
        if (c == EOF)
            break;
        if (!isLetter(c)) 
            break;
        add(l);
    }
    emit(l, LWord);
    return (next){stateMain};
}

static bool isHexDigit(rune r) {
    return (r >= '0' && r <= '9') || ((r & ~0x20) >= 'A' && (r & ~0x20) <= 'F'); 
}

// stateSingleQuote consumes what's inside single quotes '...'. It assumes that
// an openning quote is already emitted as a symbol. Single quotes can't span
// multiple lines and do not have any escaping capabilities.
static next stateSingleQuote(lexer *l) {
    while (true) {
        rune c = cur(l);
        if (c == EOF || c == '\n') {
            emitLoaded(l, LQuote);
            errorf(l, "Single quote is not closed");
            return (next){stateMain};
        }
        if (c == '\'') {
            emitLoaded(l, LQuote);
            add(l);
            emit(l, LSymbol);
            break;
        }
        add(l);
    }
    return (next){stateMain};
}

static void consumeEscapeSequence(lexer *l) {
    add(l); // slash

    int n;
    switch (cur(l)) {
    case EOF:
        emit(l, LEscaped);
        errorf(l, "Expected continuation of an escape sequence but got end of file");
        return;

    case 'a': case 'b': case 'n': case 'r':
    case 't': case 'v': case '\"': case '\\':
        add(l);
        emit(l, LEscaped);
        break;

    case 'U': // 4 byte unicode value, 8 hex digits
        add(l);
        if (8 != (n = addN(l, isHexDigit, 8))) {
            emit(l, LEscaped);
            errorf(l, "Expected 8 hex digits after \\U but got %d", n);
        }
        emit(l, LEscaped);
        break;

    case 'u': // 2 byte unicode value, 4 hex digits
        add(l);
        if (4 != (n = addN(l, isHexDigit, 4))) {
            emit(l, LEscaped);
            errorf(l, "Expected 4 hex digits after \\u but got %d", n);
        }
        emit(l, LEscaped);
        break;

    case 'x': // 1 byte value, 2 hex digits
        add(l);
        if (2 != (n = addN(l, isHexDigit, 2))) {
            emit(l, LEscaped);
            errorf(l, "Expected 2 hex digits after \\u but got %d", n);
        }
        emit(l, LEscaped);
        break;
    }
}

// stateDoubleQuote consumes what's inside double quotes '...'. It assumes that
// an openning quote is already emitted as a symbol. Double quotes can't span
// multiple lines, but they might have escaping characters, variables and
// embedded expressions in curly braces. The latter adds a lot of complexity as
// expressions might have recursively have strings.
static next stateDoubleQuote(lexer *l) {
    for (;;) {
        switch (cur(l)) {
        default:
            add(l);
            continue;

        case '{':
            emitLoaded(l, LQuote);
            add(l);
            emit(l, LSymbol);
            return (next){stateDoubleQuoteExpr};

        case '\"':
            emitLoaded(l, LQuote);
            add(l);
            emit(l, LSymbol);
            return (next){stateMain};

        case '\\':
            emitLoaded(l, LQuote);
            consumeEscapeSequence(l);
            continue;

        case '$':
            emitLoaded(l, LQuote);
            add(l);
            emit(l, LSymbol);
            while (iswalnum(cur(l))) {
                add(l);
            }
            emit(l, LWord);
            continue;

        case EOF:
        case '\n':
            emitLoaded(l, LQuote);
            errorf(l, "Double quote is not closed");
            return (next){stateMain};
        }
    }
    Panicf("not reachable");
}

static next stateDoubleQuoteExpr(lexer *l) {
    PUSH(bool, l->insideInterpolation) = true;
    PUSH(i32, l->curlyBraceBalance) = 1;

    // run lexer recursively
    spin(l, (next){stateMain});
    if (cur(l) != '\n' && l->curlyBraceBalance != 0) {
        errorf(l, "Number of '{' and '}' is somehow different by %d", l->curlyBraceBalance);
    } 

    return (next){stateDoubleQuote};
}

static next stateAngleQuoteExpr(lexer *l) {
    PUSH(bool, l->insideInterpolation) = true;
    PUSH(i32, l->curlyBraceBalance) = 1;

    // run lexer recursively
    spin(l, (next){stateMain});
    if (l->curlyBraceBalance != 0) {
        errorf(l, "Number of '{' and '}' is somehow different by %d", l->curlyBraceBalance);
    } 

    return (next){stateAngleQuote};
}

static next stateAngleQuote(lexer *l) {
    for (;;) {
        switch (cur(l)) {
        default:
            add(l);
            continue;

        case U'»':
            l->angleQuoteBalance--;
            add(l);
            emit(l, LSymbol);
            if (l->angleQuoteBalance == 0) {
                return (next){stateMain};
            }
            continue;

        case U'«':
            l->angleQuoteBalance++;
            add(l);
            emit(l, LSymbol);
            continue;

        case '{':
            emitLoaded(l, LQuote);
            add(l);
            emit(l, LSymbol);
            return (next){stateAngleQuoteExpr};

        case '\\':
            emitLoaded(l, LQuote);
            consumeEscapeSequence(l);
            continue;

        case EOF:
        case '\n':
            emitLoaded(l, LQuote);
            errorf(l, "Double quote is not closed");
            return (next){stateMain};
        }
    }
    Panicf("not reachable");

    
    return (next){stateMain};
}
