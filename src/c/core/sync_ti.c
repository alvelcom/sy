// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/fmt.h"
#include "core/reflection.h"
#include "core/sync.h"

static Error nsyncMuFormat(void *self, struct Format fmt, Writer w) {
    char buf[1024];
    if (fmt.hash || fmt.plus) {
        nsync_mu_debug_state_and_waiters(self, buf, sizeof(buf));
    } else {
        nsync_mu_debug_state(self, buf, sizeof(buf));
    }
    Str s = {buf, strnlen(buf, sizeof(buf))};
    return FPuts(s, w);

}
TYPE_INFO(NSyncMuPtr, .Format = nsyncMuFormat);

static Error nsyncCVFormat(void *self, struct Format fmt, Writer w) {
    char buf[1024];
    if (fmt.hash || fmt.plus) {
        nsync_cv_debug_state_and_waiters(self, buf, sizeof(buf));
    } else {
        nsync_cv_debug_state(self, buf, sizeof(buf));
    }
    Str s = {buf, strnlen(buf, sizeof(buf))};
    return FPuts(s, w);
}
TYPE_INFO(NSyncCVPtr, .Format = nsyncCVFormat);

static Error nsyncNoteFormat(void *self, struct Format fmt, Writer w) {
    NSyncNote note = self;
    Str s = nsync_note_is_notified(note) ? S("fired") : S("off");

    if (fmt.plus || fmt.hash) {
        return FPrintf(w, "NSyncNote{%s}", s);
    }

    return FPuts(s, w);
}
TYPE_INFO(NSyncNote, .Format = nsyncNoteFormat);

static Error nsyncCounterFormat(void *self, struct Format fmt, Writer w) {
    NSyncCounter counter = self;
    usize x = nsync_counter_value(counter);

    if (fmt.plus || fmt.hash) {
        return FPrintf(w, "NSyncCounter{%zu}", x);
    }
    return FPrintf(w, "%zu", x);
}
TYPE_INFO(NSyncCounter, .Format = nsyncCounterFormat);

static Error nsyncWaitableFormat(void *self, struct Format fmt, Writer w) {
    struct nsync_waitable_s *waitable = self;

    Str s = S("unknown-waitable");
    const TypeInfo *typeInfo = &PtrTI;
    if (waitable->funcs == &nsync_note_waitable_funcs) {
        s = S("NSyncNote");
        typeInfo = &NSyncNoteTI;
    } else if (waitable->funcs == &nsync_counter_waitable_funcs) {
        s = S("NSyncCounter");
        typeInfo = &NSyncCounterTI;
    } else if (waitable->funcs == &nsync_cv_waitable_funcs) {
        s = S("NSyncCV");
        typeInfo = &NSyncCVPtrTI;
    }

    return FPrintf(w, "%s{%v}", s, typeInfo, waitable->v);
}
TYPE_INFO(NSyncWaitablePtr, .Format = nsyncWaitableFormat);
TYPE_INFO_SLICE(NSyncWaitablePtr, NSyncWaitables);

TYPE_INFO_FIELDS(ThreadControl)
    TIFIELD(ThreadControl, tid,       &u64TI),
    TIFIELD(ThreadControl, status,    &u8TI),
    TIFIELD(ThreadControl, stop,      &NSyncNoteTI),
    TIFIELD(ThreadControl, forceStop, &NSyncNoteTI),
END_TYPE_INFO_FIELDS
