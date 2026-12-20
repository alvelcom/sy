// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/bytes.h"
#include "core/bufread.h"

#include "vm/sourcereader.h"

void InitSourceReader(struct SourceReader *sr, Bytes buf, Source *src) {
    *sr = (struct SourceReader){
        .buf = buf,
        .src = src,
    };
}
void FinalizeSourceReader(struct SourceReader *sr) {
    MClean(&sr->current);
}

static void own(struct SourceReader *sr) {
    assert(sr->out.len < sr->buf.cap);
    memmove(sr->buf.a, sr->out.a, sr->out.len);
    sr->buf.len = sr->out.len;
    sr->out = sr->buf;
}

static isize append(struct SourceReader *sr, Bytes b, isize bOffset) {
    if (sr->out.len < bOffset) {
        // switch from reading from a shared sr->buf to forwarding
        isize oldLen = sr->out.len;
        bOffset -= sr->out.len;
        sr->out = SHIFT(b, bOffset);
        return sr->out.len - oldLen;
    }

    // ALAS forwarding can't be used

    // compact: move data to the start of sr->buf
    if (sr->out.len > 0) {
        own(sr);
    } else {
        sr->buf.len = 0;
    }

    isize toCopy = MIN(b.len - bOffset, sr->buf.cap - sr->buf.len);
    FixedBytesWrite(&sr->buf, SUBSLICE(b, bOffset, bOffset + toCopy));
    sr->out = sr->buf;
    return toCopy;
}

static Error srFetch(void *self) {
    struct SourceReader *sr = self;

    if (VIsStr(sr->current.v)
        && !BytesInsideOf(sr->buf, sr->out)
        && 0 < sr->out.len && sr->out.len < sr->buf.cap
    ) {
        own(sr);
        MClean(&sr->current);
    }

    for (;;) {
        if (VZero(sr->current.v)) {
            sr->current.v = SourceNext(NULL, sr->src);
            sr->curOffset = 0;
        }
        Error err = AS(sr->current.v, Error);
        if (err.tab) {
            return err;
        }
        if (VIsStr(sr->current.v)) {
            Str s = VStrRef(&sr->current.v);
            if (s.len > sr->curOffset) {
                sr->curOffset += append(sr, StrToBytes(s), sr->curOffset);
                return NoError;
            } else {
                append(sr, B("\n"), 0);
                MClean(&sr->current);
                return NoError;
            }
        }
        DirectReader dr = AS(sr->current.v, DirectReader);
        if (dr.tab) {
            isize len = sr->out.len;
            if (sr->out.a != sr->buf.a) {
                if (len > 0) {
                    own(sr);
                } else {
                    sr->buf.len = 0;
                    sr->out = sr->buf;
                }
            }
            sr->out.cap = sr->buf.cap;
            Error err = ICALL(dr, Read, &sr->out, 0);
            if (!err.tab) {
                return NoError;
            }
            if (ErrEq(err, ErrEOF)) {
                FREE(err);
                MClean(&sr->current);
                if (len == sr->out.len) {
                    continue;
                }
                return NoError;
            }
            return err;
        }

        defer { MClean(&sr->current); }
        return Errorf("sourcereader", "expected string, got %s", VTypeName(sr->current.v));
    }
}

static Error srRead(void *self, Bytes *buf) {
    struct SourceReader *sr = self;
    TRY(srFetch(sr));

    Bytes space = SLICE_UNUSED(*buf);
    isize toCopy = MIN(space.len, sr->out.len);
    FixedBytesWrite(buf, SUBSLICE(sr->out, 0, toCopy));
    sr->out = SHIFT(sr->out, toCopy);
    return NoError;
}

IMPLEMENT_CUSTOM(Reader, SourceReader, struct SourceReader)
    .Read = srRead,
    .Fetch = srFetch,

END_IMPLEMENT
