// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/bytes.h"
#include "core/unicode.h"

#include "vm/command.h"
#include "vm/type_error.h"

typedef struct {
    Zone *zone;
    Str in;
    Values out;
    Bytes buf;
    Error err;
} splitState;

// Spinner FSM
typedef struct splitFunc {
    struct splitFunc (*func)(splitState *state);
} splitFunc;

static void splitFlush(splitState *state) {
   ZVALUES_APPEND(
       state->zone, state->out,
       MkStr(state->zone, BytesToStr(state->buf))
   );
   state->buf.len = 0;
}

static splitFunc splitSpace(splitState *state);
static splitFunc splitSingle(splitState *state);
static splitFunc splitDouble(splitState *state);
static splitFunc splitNormal(splitState *state);

static splitFunc splitSpace(splitState *state) {
    state->buf.len = 0;
    for (; state->in.len > 0; state->in = SHIFT(state->in, 1)) {
        char c = state->in.a[0];
        switch (c) {
        case ' ': case '\t': case '\v':
            continue;
        case '\'':
            state->in = SHIFT(state->in, 1);
            return (splitFunc){ splitSingle };
        case '"':
            state->in = SHIFT(state->in, 1);
            return (splitFunc){ splitDouble };
        default:
            return (splitFunc){ splitNormal };
        }
    }
    return (splitFunc){ NULL };
}

static splitFunc splitSingle(splitState *state) {
    for (; state->in.len > 0; state->in = SHIFT(state->in, 1)) {
        char c = state->in.a[0];
        switch (c) {
        case '\'':
            state->in = SHIFT(state->in, 1);
            return (splitFunc){ splitNormal };
        default:
            ZBYTES_APPEND(state->zone, state->buf, c);
        }
    }
    state->err = Errorf("shlex", "single quote is not closed");
    return (splitFunc){ NULL };
}

static splitFunc splitDouble(splitState *state) {
    for (; state->in.len > 0; state->in = SHIFT(state->in, 1)) {
        char c = state->in.a[0];
        switch (c) {
        case '"':
            state->in = SHIFT(state->in, 1);
            return (splitFunc){ splitNormal };
        case '\\':
            state->in = SHIFT(state->in, 1);
            if (state->in.len == 0) {
                state->err = Errorf("shlex", "bad trailing escape");
                return (splitFunc){ NULL };
            }
            c = state->in.a[0];
            if (-1 == StrIndexByte(S("$`\"\\\n"), c)) {
                ZBYTES_APPEND(state->zone, state->buf, '\\');
            }
            ZBYTES_APPEND(state->zone, state->buf, c);
            break;
        case '$':
            state->err = Errorf("shlex", "dollar $ must be properly quoted");
            return (splitFunc){ NULL };
        case '`':
            state->err = Errorf("shlex", "backquote ` must be properly quoted");
            return (splitFunc){ NULL };
        default:
            ZBYTES_APPEND(state->zone, state->buf, c);
        }
    }
    state->err = Errorf("shlex", "double quote is not closed");
    return (splitFunc){ NULL };
}

static splitFunc splitNormal(splitState *state) {
   for (; state->in.len > 0; state->in = SHIFT(state->in, 1)) {
       char c = state->in.a[0];
       switch (c) {
       case ' ': case '\t': case '\n':
           splitFlush(state);
           return (splitFunc){ splitSpace };
       case '\'':
           state->in = SHIFT(state->in, 1);
           return (splitFunc){ splitSingle };
       case '"':
           state->in = SHIFT(state->in, 1);
           return (splitFunc){ splitDouble };
       case '|': case '&': case ';': case '<':
       case '>': case '(': case ')': case '$':
       case '`': case '*': case '?': case '[':
       case '~':
            state->err = Errorf("shlex", "symbol %c must be quoted", c);
            return (splitFunc){ NULL };
       case '\\':
           state->in = SHIFT(state->in, 1);
           if (state->in.len == 0) {
                state->err = Errorf("shlex", "bad trailing escape");
                return (splitFunc){ NULL };
           }
           c = state->in.a[0];
           if (c == '\n') {
               continue;
           }
           /* fallthrough */
       default:
           ZBYTES_APPEND(state->zone, state->buf, c);
       }
   }
   splitFlush(state);
   return (splitFunc){ NULL };
}

static Error split(void *self, VM *vm, i32 inLen) {
    assert(inLen == 1);
    assert(vm->argstack.len == 1);

    if (VType(LAST(vm->argstack).v) == VList) {
        return NoError;
    }

    Value v = MTake(&IDX(vm->argstack, 0));
    defer { VRelease(v); }

    if (!VIsStr(v)) {
        VMArgsRestore(vm);
        return MkVMError(
            vm, "can't split ", VTypeName(v), ", a string is expected"
        );
    }

    splitState state = {
        .zone = vm->zone,
        .in = VStrRef(&v),
        .out = ZValues(vm->zone, 3),
        .buf = {},
    };
    defer { free(state.buf.a); }

    splitFunc fsm = { splitSpace };
    while (fsm.func != NULL) {
        fsm = fsm.func(&state);
    }

    vm->argstack.a[0].v = MkListFromValues(state.out);
    if (state.err.tab) {
        VMArgsRestore(vm);
        return state.err;
    }
    return NoError;
}

typedef struct {
    Bytes result;
    Bytes tmp;
    bool first;
} joinState;

static Error joinWrite(void *self, Value CONSUME v) {
    joinState *state = self;
    defer { VRelease(v); }

    if (!state->first) {
        BytesWrite(&state->result, B(" "));
    } else {
        state->first = false;
    }

    Str tmp;
    if (VIsStr(v)) {
        tmp = VStrRef(&v);
    } else {
        state->tmp.len = 0;
        TRY(VTermWrite(v, MkIface(BytesWriter, &state->tmp)));
        tmp = BytesToStr(state->tmp);
    }


    static const Str safeChars = S("_+-/%:=@,.");
    bool safe = true;
    for (isize i = 0; i < tmp.len; ) {
        rune r = StrNextRune(tmp, &i); 
        UnicodeCategory cat = RuneGeneralCategory(r);
        if (cat == UnicodeL || cat == UnicodeM || cat == UnicodeN) {
            continue;
        }
        if (r < 128 && -1 != StrIndexByte(safeChars, r)) {
            continue;
        }
        safe = false;
        break;
    }

    if (safe) {
        BytesWrite(&state->result, StrToBytes(tmp));
        return NoError;
    }
    
    Bytes result = state->result;
    ZBYTES_APPEND(vm->zone, result, '"');
    for (isize i = 0; i < tmp.len; i++) {
        switch (tmp.a[i]) {
        case '$': case '`': case '"': case '\\':
            ZBYTES_APPEND(vm->zone, result, '\\');
        default:
            ZBYTES_APPEND(vm->zone, result, tmp.a[i]);
        }
    }
    state->result = result;
    ZBYTES_APPEND(vm->zone, state->result, '"');

    return NoError;
}

static Error join(void *self, VM *vm, i32 inLen) {
    if (VIsStr(LAST(vm->argstack).v)) {
        return NoError;
    }

    joinState state = {
        .result = ZBytes(vm->zone, 0),
        .first = true,
    };
    defer { free(state.tmp.a); }

    Value v = MTake(&LAST(vm->argstack));
    Error err = VIterate(v, MkFunc(ValueIterator, joinWrite, &state));
    vm->argstack.a[0].v = MkStrFromBytes(state.result);
    if (err.tab) {
        VMArgsRestore(vm);
        return err;
    }
    return NoError;
}

IMPLEMENT_CUSTOM(Cmd, FromSingleShLexCmd, Str)
    .RunStack = split,
END_IMPLEMENT

IMPLEMENT_CUSTOM(Cmd, ToSingleShLexCmd, Str)
    .RunStack = join,
END_IMPLEMENT
