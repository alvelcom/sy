// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"

#include "vm/alloc.h"
#include "vm/linebuilder.h"

Writer InitLineBuilder(LineBuilder *lb, Zone *z, Sink *s) {
    *lb = (LineBuilder){
        .text = ZBytes(lb->zone, PAGE_SIZE - ValueSize),
        .lines = ZValues(lb->zone, 128 - 1),
        .processed = ValueSize,

        .zone = z,
        .sink = s,
    };
    InitStrBytes(lb->text);
    return MkIface(LineBuilderWriter, lb);
}

static void process(LineBuilder *lb) {
    isize i;
    for (i = lb->processed; i < lb->text.len; i++) {
        Bytes rest = SUBSLICE(lb->text, i, lb->text.len);
        isize next = StrIndexByte(BytesToStr(rest), '\n');
        if (next < 0) {
            break;
        }

        APPEND(lb->lines, MkStrFromOffsetBytes(lb->text, i, i + next));
        i += next;
    }
    lb->processed = i;
    return;
}

Error FinalizeLineBuilder(LineBuilder *lb) {
    process(lb);
    if (lb->processed < lb->text.len) {
        // threat unfinished line as a proper one
        APPEND(
            lb->lines,
            MkStrFromOffsetBytes(lb->text, lb->processed, lb->text.len)
        );
    }
    FinalizeStrBytes(lb->text);
    lb->text = (Bytes){};

    Error err = SinkPutBatch(lb->sink, MkListFromValues(lb->lines));
    lb->lines = (Values){};
    return err;
}

static Error lbWrite(void *self, Bytes data) {
    LineBuilder *lb = self;
    Bytes unused = SLICE_UNUSED(lb->text);
    if (data.len && unused.len) {
        isize copy = MIN(data.len, unused.len);
        memcpy(unused.a, data.a, copy);
        lb->text.len += copy;
        data = SUBSLICE(data, copy, data.len);
    }

    process(lb);
    if (lb->text.len < lb->text.cap) {
        return NoError;
    }

    isize left = lb->text.len - lb->processed;
    isize newCap = MAX(PAGE_SIZE - ValueSize, 2 * (left + data.len));
    Bytes newSpace = ZBytes(lb->zone, newCap);
    InitStrBytes(newSpace);
    if (left > 0) {
        memcpy(newSpace.a + newSpace.len, &IDX(lb->text, lb->processed), left);
        lb->text.len -= left;
        newSpace.len += left;
    }
    TRY(FinalizeLineBuilder(lb));
    lb->text = newSpace;
    lb->processed = ValueSize;
    lb->lines = ZValues(lb->zone, 128 - 1);
    return lbWrite(lb, data);
}

TYPE_INFO_FIELDS(LineBuilder)
    TIFIELD(LineBuilder, text, &BytesTI),
    TIFIELD(LineBuilder, lines, &ValuesTI),
    TIFIELD(LineBuilder, processed, &isizeTI),
    TIFIELD(LineBuilder, zone, &ZoneTI),
    TIFIELD(LineBuilder, sink, &SinkTI),
END_TYPE_INFO_FIELDS

IMPLEMENT(Writer, LineBuilder)
    .Write = lbWrite,
END_IMPLEMENT

