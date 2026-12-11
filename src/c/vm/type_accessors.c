// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/io.h"
#include "core/hash.h"

#include "vm/alloc.h"
#include "vm/command.h"
#include "vm/type_strs_proto.h"
#include "vm/value.h"

/*
 * Format Accessor
 */
struct SFormatAccessor {
    STORED_NORMAL_HEADER;

    MemValue colon;
    MemValue at;
    MemValue name;
};

Value MkFormatAccessor(VM *vm, Value root) {
    struct SFormatAccessor *s = (void *)ZAlloc(vm->zone, VFormatAccessor, ZSIZEOF(struct SFormatAccessor));
    s->refsEnd = 2;

    s->name.v = VReference(LAST(vm->argstack).v);

    VMArgsPush(vm, MkIStrLit("single"));
    VMArgsPush(vm, MkIStrLit("from"));
    ExValues tmp = vm->argstack;
    VMArgsSave(vm, vm->argstack.len);
    MCopyAll(E2Ms(vm->argstack), E2Ms(tmp));
    Value v = MkWrapCmd(vm, root, MkNull);
    if (IS(v, Error)) {
        VMArgsRestore(vm);
        ZFree((void *)s);
        return v;
    }
    s->colon.v = v;

    LAST(vm->argstack).v = MkIStrLit("to");
    v = MkWrapCmd(vm, root, MkNull);
    if (IS(v, Error)) {
        ZFree((void *)s);
        return v;
    }
    s->at.v = v;

    return (Value){.ref = {
        .hdr = VTNormalHdr(VFormatAccessor),
        .ptr = (void *)s
    }};
}

Value MkReFormatAccessor(VM *vm, Value root) {
    Value out = MkFormatAccessor(vm, root);
    if (out.type == VFormatAccessor) {
        out.type = VReFormatAccessor;
    }
    return out;
}

static Error storedFmtFrom(void *self, VM *vm, i32 inLen) {
    struct SFormatAccessor *s = self;
    RETURN_TAILCALL(AS(s->colon.v, Cmd), RunStack, vm, inLen); 
}
static Error storedFmtTo(void *self, VM *vm, i32 inLen) {
    struct SFormatAccessor *s = self;
    RETURN_TAILCALL(AS(s->at.v, Cmd), RunStack, vm, inLen); 
}

IMPLEMENT(FmtCmd, Stored)
    .From = storedFmtFrom,
    .To = storedFmtTo,
END_IMPLEMENT

IMPLEMENT_CUSTOM(FmtCmd, StoredRevFmtCmd, Stored)
    .selfTI = &StoredTI,
    .From = storedFmtTo,
    .To = storedFmtFrom,
END_IMPLEMENT
            

Value FmtCmdToFormatAccessor(FmtCmd fmt) {
    Stored *s = MUST_CAST(fmt, StoredFmtCmd);
    return VReference(((Value){.ref = {
        .hdr = VTNormalHdr(VFormatAccessor),
        .ptr = s
    }}));
}
Value FmtCmdToReFormatAccessor(FmtCmd fmt) {
    Stored *s = MUST_CAST(fmt, StoredFmtCmd);
    return VReference(((Value){.ref = {
        .hdr = VTNormalHdr(VReFormatAccessor),
        .ptr = s
    }}));
}

FmtCmd FormatAccessorToFmtCmd(Value v) {
    assert(VType(v) == VFormatAccessor || VType(v) == VReFormatAccessor);
    return MkIface(StoredFmtCmd, (Stored *)v.ref.ptr);
}

/*
 * All Other Accessors
 */
Value MkIdentityAccessor() {
    return (Value){.tag = VTPlain, .type = VAccessor };
}
Value MkIndexIntAccessor(isize idx) {
    return (Value){._int = {{ .tag = VTPlain, .type = VIndexIntAccessor}, .i = idx }};
}
Value MkFieldAccessor(Zone *z, Str key){
    return MkSmallStr(z, VFieldAccessor, key);
}

Value MkSliceAccessor(Zone *z, Value CONSUME begin, Value CONSUME end) {
    Stored *s = ZAlloc(z, VSliceAccessor, 2);
    MSet(&s->a[0], begin);
    MSet(&s->a[1], end);
    return (Value){.ref = {
        .hdr = VTNormalHdr(VSliceAccessor),
        .ptr = s
    }};
}

Value MkAccessorFromValues(Values in) {
    assert(in.len <= in.cap);
    assert((in.cap & 1) == 0);

    if (in.len == 2) {
        Value out = in.a[1];
        ZFreeAny(in.a);
        return out;
    }

    Stored *arr = (void *)in.a;
    *arr = (Stored){
        .refCounter = 1,
        .size = in.cap - 1,
        .refsEnd = in.len - 1,
    };
    return (Value){.ref = {
        .hdr = VTNormalHdr(VAccessor),
        .data = in.len - 1,
        .ptr = arr,
    }};
}

Value VFollow(VM *vm, CONSUME Value in, CONSUME Value path) {
    defer { VRelease(path); }

    switch (VType(path)) {
    case VIndexIntAccessor:
        return VIndexInt(in, ISIZE(path._int.i));
    case VSliceAccessor: {
        Stored *s = VStored(path);
        return VTypeTab(in)->Slice(in, s->a[0].v, s->a[1].v);
    }
    case VFieldAccessor: {
        Value name = MkStr(vm->zone, VSmallStrRef(&path));
        defer { VRelease(name); }
        return VIndex(in, name);
    }
    case VAccessor: {
        if (in.tag == VTPlain) {
            return in;
        }
        Stored *s = path.ref.ptr;
        for (i32 i = 0; i < path.ref.data; i++) {
            in = VFollow(vm, in, VBorrow(s->a[i].v));
        }
        return in;
    }

    case VFormatAccessor: {
        struct SFormatAccessor *s = (void *)path.ref.ptr;
        return VCall1(vm, s->colon.v, in);
    }

    case VReFormatAccessor: {
        struct SFormatAccessor *s = (void *)path.ref.ptr;
        return VCall1(vm, s->at.v, in);
    }

    default:
        Panicf("VFollow: %s is not an accessor", VTypeName(path));
    }
}

u128 vAccessorHash(Value v, u128 chain) {
    if (v.tag != VTRef) {
        return HashCombine(chain, (u128){ 0xc4d8eef7bd6a36d5, 0xe46b1664ece6ccb6 });
    }
    for (i32 i = 0; i < v.ref.data; i++) {
        Value sub = v.ref.ptr->a[i].v;
        chain = VTypeTab(sub)->Hash(sub, chain);
    }
    return HashCombine(chain, (u128){ 0x57a0246d8d50f76f, v.ref.data });
}

static Error format(Value v, Writer w) {
    switch (VType(v)) {
    case VFieldAccessor:    return FPrintf(w, "[%q]", VSmallStrRef(&v));
    case VIndexIntAccessor: return FPrintf(w, "[%d]", v._int.i);       

    case VFormatAccessor: 
    case VReFormatAccessor:
        struct SFormatAccessor *s = (void *)v.ref.ptr;
        return UNTIL_ERROR(
            FPuts(v.type == VFormatAccessor ? S(":") : S("@"), w),
            FPuts(VStrRef(&s->name.v), w)
        );

    case VAccessor:
        if (v.tag != VTRef) {
            return NoError;
        }

        for (i32 i = 0; i < v.ref.data; i++) {
            TRY(format(v.ref.ptr->a[i].v, w));
        }
        return NoError;

    default:
        Panicf("AccessorFormat: bad type %s", VTypeName(v));
    }
}

Error vAccessorFormat(Value v, struct Format fmt, Writer w) {
    TRY(FPutLit("$", w));
    return format(v, w);;
}

static Error pretty(Value v, RichBlock b) {
    switch (VType(v)) {
    case VFieldAccessor:
        return RichPrint(
            b,
            NO_BREAK, "[",
            STR_STYLE, F(.verb='q'), VSmallStrRef(&v),
            "]"
        );

    case VIndexIntAccessor: 
        return RichPrint(b, NO_BREAK, "[", NUM_STYLE, v._int.i, "]");

    case VSliceAccessor: {
        Stored *s = VStored(v);
        Value begin = s->a[0].v;
        Value end = s->a[1].v;
        TRY(RichPrint(b, NO_BREAK, "["));
        if (VType(begin) != VNull) {
            TRY(VTypeTab(begin)->Pretty(begin, b));
        }
        TRY(RichPrint(b, ".."));
        if (VType(end) != VNull) {
            TRY(VTypeTab(end)->Pretty(end, b));
        }
        TRY(RichPrint(b, "]"));
        return NoError;
    }

    case VFormatAccessor:
    case VReFormatAccessor:
        struct SFormatAccessor *s = (void *)v.ref.ptr;
        return RichPrint(
            b,
            NO_BREAK, v.type == VFormatAccessor ? S(":") : S("@"),
            FMT_STYLE, VStrRef(&s->name.v)
        );

    case VAccessor:
        if (v.tag != VTRef) {
            return NoError;
        }

        for (i32 i = 0; i < v.ref.data; i++) {
            TRY(pretty(v.ref.ptr->a[i].v, b));
        }
        return NoError;

    default:
        Panicf("AccessorPretty: bad type %s", VTypeName(v));
    }
}

Error vAccessorPretty(Value v, RichBlock b) {
    TRY(RichPrint(b, "$"));
    return pretty(v, b);
}

