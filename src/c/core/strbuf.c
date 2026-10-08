// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/bytes.h"
#include "core/reflection.h"
#include "core/strbuf.h"

StrBuf StrBufGrow(StrBuf sb, i32 request) {
    assert(likely(request >= 0));

    char *oldPtr = sb.a;
    u32   oldCap = abs(sb.cap);
    if (likely(request <= oldCap)) {
        return sb;
    }
   
    sb.cap = MAX(oldCap * 2, ROUNDUP(32u, request));

    sb.a = aligned_alloc(32, sb.cap);
    if (oldPtr) {
        memcpy(sb.a, oldPtr, sb.len);
        if (oldCap > 0) {
            free(oldPtr);
        }
    }
    return sb;
}

StrBuf StrBufAppend(StrBuf sb, Str s) {
    if (s.len > 0) {
        sb = StrBufGrow(sb, sb.len + s.len);
        memcpy(sb.a + sb.len, s.a, s.len);
        sb.len += s.len;
    }
    return sb;
}

StrBuf StrBufAppendArena(Arena *a, StrBuf sb, Str s) {
    i32 cap = abs(sb.cap);
    if (cap < sb.len + s.len) {
        isize newCap = cap > 1024 ? cap * 2 : (cap ? cap * 4 : 16);
        newCap = MAX(newCap, ROUNDUP(16, sb.len + s.len));
        if (sb.cap > 0) {
            sb.a = ArenaRealloc(a, sb.a, sb.cap, newCap, alignof(typeof(*sb.a)));
        } else {
            sb.a = ArenaAlloc(a, alignof(typeof(*sb.a)), newCap);
        }
        sb.cap = newCap;
    }
    if (s.len) {
        memcpy(sb.a + sb.len, s.a, s.len);
        sb.len += s.len;
    }
    return sb;
}

i32 StrBufWrite(StrBuf *sb, Str s) {
    if (s.len == 0) {
        return 0;
    }

    *sb = StrBufGrow(*sb, sb->len + s.len);
    memcpy(sb->a + sb->len, s.a, s.len);
    sb->len += s.len;

    return s.len;
}

TYPE_INFO_FIELDS(StrBuf)
    TIFIELD(StrBuf, a, &PtrTI),
    TIFIELD(StrBuf, len, &i32TI),
    TIFIELD(StrBuf, cap, &i32TI),
END_TYPE_INFO_FIELDS

static Error bytesWrite(void *self, Bytes buf) {
    BytesWrite(self, buf);
    return NoError;
}

static Error fixedBytesWrite(void *self, Bytes buf) {
    Bytes *b = self;
    Bytes empty = SLICE_UNUSED(*b);
    isize len = MIN(empty.len, buf.len);
    if (len > 0) {
        memcpy(empty.a, buf.a, len);
    }
    b->len += len;
    return len == buf.len ? NoError : ErrEnough;
}

static Error bytesFlush(void *self) {
    return NoError;
}

IMPLEMENT(Writer, Bytes)
    .Write = bytesWrite,
    .Flush = bytesFlush,
END_IMPLEMENT

IMPLEMENT_CUSTOM(Writer, FixedBytesWriter, Bytes)
    .Write = fixedBytesWrite,
    .Flush = bytesFlush,
END_IMPLEMENT

static StrBufChainElement *chainAdd(StrBufChain *chain) {
    // allocate the rest of the current arena page
    isize alloc = ArenaGetInstantFree(chain->arena) & ~(usize)0xF;
    if (alloc < sizeof(StrBufChainElement) + 32) {
        // 32 is too small, allocate bigger element
        alloc = 1024;        
    }
    alloc = MIN(alloc, (isize)2048);
    StrBufChainElement *p = ArenaAlloc(chain->arena, alignof(void *), alloc);
    p->next = NULL;
    p->len = 0;
    p->cap = alloc - sizeof(StrBufChainElement);
    if (!chain->head) {
        chain->head = p;
        chain->tail = p;
    } else {
        chain->tail->next = p;
        chain->tail = p;
    }
    return p;
}

static Error strBufChainWrite(void *self, Bytes buf) {
    StrBufChain *chain = self;
    if (buf.len <= 0) {
        return NoError;
    }

    assert(chain);
    assert(chain->arena);
    if (!chain->head) {
        chainAdd(chain);
    }

    isize bytes = buf.len;
    for (;;) {
        isize chop = MIN(buf.len, (isize)chain->tail->cap - chain->tail->len);
        memcpy(chain->tail->a + chain->tail->len, buf.a, chop);
        chain->tail->len += chop;

        buf = SUBSLICE(buf, chop, buf.len);
        if (buf.len == 0) {
            break;
        }

        chainAdd(chain);
    }

    chain->len += bytes;

    return NoError;
}

Str StrBufChainToStr(Arena *a, StrBufChain *chain) {
    char *out = ArenaAlloc(a, 1, chain->len);
    char *p = out;
    for (StrBufChainElement *q = chain->head; q != NULL; q = q->next) {
        memcpy(p, q->a, q->len);
        p += q->len;
    }
    return (Str){ out, chain->len };
}

char *StrBufChainToCStr(Arena *a, StrBufChain *chain) {
    char *out = ArenaAlloc(a, 1, chain->len + 1);
    char *p = out;
    for (StrBufChainElement *q = chain->head; q != NULL; q = q->next) {
        memcpy(p, q->a, q->len);
        p += q->len;
    }
    *p = '\0';
    return out;
}

Error StrBufChainWriteTo(StrBufChain *chain, Writer w) {
    for (StrBufChainElement *el = chain->head; el; el = el->next) {
        Error err = ICALL(w, Write, (Bytes){ el->a, el->len });
        if (err.tab) {
            return err;
        }
    }

    return NoError;
}

TYPE_INFO_FIELDS(StrBufChainElement)
    TIFIELD(StrBufChainElement, next, &StrBufChainElementTI, .deref=true),
    TIFIELD(StrBufChainElement, len, &i32TI),
    TIFIELD(StrBufChainElement, cap, &i32TI),
END_TYPE_INFO_FIELDS

TYPE_INFO_FIELDS(StrBufChain)
    TIFIELD(StrBufChain, arena, &PtrTI),
    TIFIELD(StrBufChain, head, &StrBufChainElementTI, .deref=true),
    TIFIELD(StrBufChain, tail, &PtrTI),
    TIFIELD(StrBufChain, len, &isizeTI),
END_TYPE_INFO_FIELDS

IMPLEMENT(Writer, StrBufChain)
    .Write = strBufChainWrite,
END_IMPLEMENT

static Error arenaBytesWrite(void *self, Bytes data) {
    ArenaBytes *ab = self;
    Bytes unused = SLICE_UNUSED(ab->buf);
    if (unused.len < data.len) {
        isize target = ROUNDUP(16, ab->buf.len + data.len);
        isize cap = MAX(target, ab->buf.cap * 2);
        char *ptr = ArenaRealloc(ab->arena, ab->buf.a, ab->buf.cap, cap, 16);
        if (unlikely(!ptr)) {
            return ErrOutOfMemory;
        }
        ab->buf = (Bytes){ ptr, ab->buf.len, cap };
        unused = SLICE_UNUSED(ab->buf);
    }
    if (data.len) {
        memcpy(ab->buf.a + ab->buf.len, data.a, data.len);
        ab->buf.len += data.len;
    }
    return NoError;
}

TYPE_INFO(ArenaBytes);
IMPLEMENT(Writer, ArenaBytes)
    .Write = arenaBytesWrite,
END_IMPLEMENT
