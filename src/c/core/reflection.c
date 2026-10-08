// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/reflection.h"

#include "core/error.h"
#include "core/fmt.h"

TYPE_INFO(i8);
TYPE_INFO(u8);
TYPE_INFO(i16);
TYPE_INFO(u16);
TYPE_INFO(i32);
TYPE_INFO(u32);
TYPE_INFO(i64);
TYPE_INFO(u64);
TYPE_INFO(isize);
TYPE_INFO(usize);
TYPE_INFO(char);
TYPE_INFO(void);

TYPE_INFO_SLICE(i32, i32s);
TYPE_INFO_SLICE(i64, i64s);
TYPE_INFO_SLICE(u32, u32s);
TYPE_INFO_SLICE(u64, u64s);
TYPE_INFO_SLICE(Str, Strs);
TYPE_INFO_SLICE(CStr, CStrs);
TYPE_INFO_SLICE(char, Bytes);
TYPE_INFO_SLICE(Bytes, Bytess);
TYPE_INFO_SLICE(Interface, Interfaces);

TYPE_INFO(Empty);

const TypeInfo boolTI = {
    .ifaceTI = &TITI,
    .selfTI = &boolTI,
    .size = sizeof(bool),
    .align = alignof(bool),
    .name = S("bool"),
};

const TypeInfo PtrTI = {
    .ifaceTI = &TITI,
    .selfTI = &PtrTI,
    .size = sizeof(void *),
    .align = alignof(void *),
    .name = S("void *"),
};

const TypeInfo CStrTI = {
    .ifaceTI = &TITI,
    .selfTI = &CStrTI,
    .size = 0,
    .align = 1,
    .name = S("char *"),
};

const TypeInfo InterfaceTI = {
    .ifaceTI = &TITI,
    .selfTI = &InterfaceTI,
    .size = sizeof(Interface),
    .align = alignof(Interface),
    .name = S("Interface"),
    .iface = true,
    .maybeEmpty = true,
};

TYPE_INFO(Str);
TYPE_INFO(ZStr);
TYPE_INFO(InlineStr);
TYPE_INFO_IFACE(TI);

static Error codeLocationFormat(void *self, struct Format fmt, Writer w) {
    CodeLocation *cl = self;
    return FPrint(w, cl->func, " at ", cl->file, ":", cl->line);
}

TYPE_INFO(CodeLocation, .Format = codeLocationFormat);

const TypeInfo TypeInfoFieldTI = {
    .ifaceTI = &TITI,
    .selfTI = &TypeInfoFieldTI,
    .size = sizeof(TypeInfoField),
    .align = alignof(TypeInfoField),
    .name = S("TypeInfoField"),
    .fields = (TypeInfoField[]){
        TIFIELD(TypeInfoField, name, &StrTI),
        TIFIELD(TypeInfoField, type, &TypeInfoTI),
        TIFIELD(TypeInfoField, size, &usizeTI),
        TIFIELD(TypeInfoField, offset, &usizeTI),
        {},
    },
};

const TypeInfo TypeInfoTI = {
    .ifaceTI = &TITI,
    .selfTI = &TypeInfoTI,
    .size = sizeof(TypeInfo),
    .align = alignof(TypeInfo),
    .name = S("TypeInfo"),
    .fields = (TypeInfoField[]){
        TIFIELD(TypeInfo, name,   &StrTI),
        TIFIELD(TypeInfo, selfTI, &PtrTI),
        TIFIELD(TypeInfo, size,   &usizeTI),
        TIFIELD(TypeInfo, align,  &usizeTI),
        TIFIELD(TypeInfo, fields, &TypeInfoFieldTI, .deref=true, .array=true),
        {},
    },
};

static void indent(struct Format fmt, Writer w) {
    if (fmt.width >= 0) {
        FPutLit("\n", w);
        FRepeat(S("    "), fmt.width, w);
    }
}

Error TypeInfoPrint(
    const TypeInfo *ti, const void *subj, struct Format fmt, Writer w
) {
    assert(ti);
    assert(ti->ifaceTI == &TITI);
    assert(ti->selfTI  == ti);

    if (ti == &i8TI)    { return FPrintf(w, "%d",  *(i8 *)subj);    }
    if (ti == &u8TI)    { return FPrintf(w, "%u",  *(u8 *)subj);    }
    if (ti == &i16TI)   { return FPrintf(w, "%d",  *(i16 *)subj);   }
    if (ti == &u16TI)   { return FPrintf(w, "%u",  *(u16 *)subj);   }
    if (ti == &i32TI)   { return FPrintf(w, "%d",  *(i32 *)subj);   }
    if (ti == &u32TI)   { return FPrintf(w, "%u",  *(u32 *)subj);   }
    if (ti == &i64TI)   { return FPrintf(w, "%ld", *(i64 *)subj);   }
    if (ti == &u64TI)   { return FPrintf(w, "%lu", *(u64 *)subj);   }
    if (ti == &usizeTI) { return FPrintf(w, "%zu", *(usize *)subj); }
    if (ti == &isizeTI) { return FPrintf(w, "%zd", *(isize *)subj); }
    if (ti == &charTI)  { return FPrintf(w, "%+q", (Str){(char *)subj, 1}); }
    if (ti == &boolTI)  { return FPrintf(w, "%zs", *(bool *)subj ? "true" : "false"); }
    if (ti == &voidTI)  { return FPrintf(w, "<void>"); }
    if (ti == &PtrTI)   { return FPrintf(w, "(%s)%p", ti->name, *(void **)subj); }
    if (ti == &CStrTI)  { return FPrintf(w, "%zq", (char *)subj); }
    if (ti == &InlineStrTI) {
        InlineStr s = *(InlineStr *)subj;
        return FPrintf(w, "%+.80q", (Str){s.a, s.len});

    }
    if (ti == &StrTI || ti == &ZStrTI)   {
        Str s = *(Str *)subj;
        if (s.len < 0) {
            return FPrintf(w, "(bad string!) *%p", subj);
        } 
        return FPrintf(w, "%+.80q", *(Str *)subj);
    }
    if (ti->enumMap) {
        assert(ti->enumSize);
        isize value = 0;
        switch (ti->size) {
        case 1: value = *(u8  *)subj; break;
        case 2: value = *(u16 *)subj; break;
        case 4: value = *(u32 *)subj; break;
        case 8: value = *(u64 *)subj; break;
        default: abort();
        }
        Str name = S("???");
        if (value < ti->enumSize) {
            name = ti->enumMap[value];
        }
        return FPrintf(w, "%d (%s)", value, name);
    }

    if (fmt.plus && fmt.width == -1) {
        fmt.width = 0;
    }
    if (fmt.plus && fmt.precision == -1) {
        fmt.precision = 10;
    }

    if (fmt.precision == 0) {
        return FPrintf(w, "(%s)(*%p)", ti->name, subj);
    }
    if (fmt.precision > 0) {
        fmt.precision -= 1;
    } else {
        fmt.precision = 2;
    }
    if (ti->Format) {
        return ti->Format((void *)subj, fmt, w);
    }

    if (!subj) {
        return FPrintf(w, "(%s *)(nil)", ti->name);
    }

    assert(subj);
    if (ti->iface) {
        Interface i = *(Interface *)subj;
        if (!i.tab) {
            FPrintf(w, "(%s)()", ti->name);
            return NoError;
        }
        assert(((uintptr_t)(i.tab)&(sizeof(void *) - 1)) == 0);
        if (!i.tab->selfTI) {
            return FPrintf(w, "(%s)(%p, %p)", i.tab->ifaceTI->name, i.tab, i.self);
        }
        assert(((uintptr_t)i.tab->selfTI&(sizeof(void *) - 1)) == 0);
        assert(i.tab->selfTI == i.tab->selfTI->selfTI);

        FPrintf(w, "(%s)(", i.tab->ifaceTI->name);
        TypeInfoPrint(i.tab->selfTI, i.self, fmt, w);
        FPutLit(")", w);
        return NoError;
    }

    if (ti->ptrTI) {
        void **ref = (void **)subj;
        if (*ref) {
            FPrintf(w, "(%s @ %p)", ti->name, *ref);
            TypeInfoPrint(ti->ptrTI, *ref, fmt, w);
            return NoError;
        } else {
            return FPrintf(w, "(%s)NULL");
        }
    }
    if (ti->ptr) {
        return FPrintf(w, "(%s)(%p)", ti->name, subj);
    }

    if (ti->slice) {
        assert(StrEqual(S("a"),   ti->fields[0].name));
        assert(StrEqual(S("len"), ti->fields[1].name));
        assert(StrEqual(S("cap"), ti->fields[2].name));

        const TypeInfo *itemTI = ti->fields[0].type;
        void *a = *(void **)(subj + ti->fields[0].offset);
        i32 len = *(i32   *)(subj + ti->fields[1].offset);

        FPrintf(w, "(%s){", ti->name);
        switch (len) {
        case 0: FPutLit("}", w); break;
        case 1: {
            if (ti->fields[0].arrayOfPtrs) {
                a = *(void **)a;
            }
            TypeInfoPrint(itemTI, a, fmt, w);
            FPutLit("}", w);
            break;
        }
        default: {
            assert(a);

            if (fmt.width >= 0) fmt.width += 1;
            indent(fmt, w);

            bool first = true;
            for (i32 i = 0; i < len; i++) {
                if (!first) {
                    FPutLit(", ", w);
                    indent(fmt, w);
                }
                first = false;

                void *addr;
                if (ti->fields[0].arrayOfPtrs) {
                    addr = ((void **)a)[i];
                } else {
                    addr = a + i*itemTI->size;
                }
                
                TypeInfoPrint(itemTI, addr, fmt, w);
            }

            if (fmt.width >= 0) fmt.width -= 1;
            indent(fmt, w);
            FPutLit("}", w);
        }
        }
        return NoError;
    }

    FPrintf(w, "(%s){", ti->name);
    if (fmt.width >= 0) fmt.width += 1;
    indent(fmt, w);

    for (i32 i = 0; ti->fields[i].name.len != 0; i++) {
        if (i > 0) {
            FPutLit(", ", w);
            indent(fmt, w);
        }
        const TypeInfoField fieldTI = ti->fields[i];
        FPrintf(w, ".%s=", fieldTI.name);

        void *field = (void *)subj + fieldTI.offset;
        if (fieldTI.deref) {
            field = *(void **)field;
            if (field == 0) {
                FPrintf(w, "NULL");
                continue;
            }
        }
        if (!fieldTI.array) {
            bool aligned = !((uintptr_t)field & (sizeof(void *) - 1));
            if (aligned && field != NULL && fieldTI.type == ti && *(void **)field != subj) {
                FPrintf(w, "SELF");
                continue;
            } 

            TypeInfoPrint(fieldTI.type, field, fmt, w);
        } else {
            isize arraySize = -1;
            if (fieldTI.arraySizeI32) {
                arraySize = *(i32 *)(subj + fieldTI.arraySizeI32);
                FPrintf(w, "[%zd]", arraySize);
            } else if (fieldTI.arraySizeU32) {
                arraySize = *(u32 *)(subj + fieldTI.arraySizeU32);
                FPrintf(w, "[%zd]", arraySize);
            } else if (fieldTI.arraySizeU16) {
                arraySize = *(u16 *)(subj + fieldTI.arraySizeU16);
                FPrintf(w, "[%zd]", arraySize);
            } else {
                FPutLit("[]", w);
            }

            FPutLit("{", w);
            if (fmt.width >= 0) fmt.width += 1;
            indent(fmt, w);

            bool first = true;
            for (isize j = 0; arraySize < 0 || j < arraySize; j++) {
                if (arraySize < 0 && !*(char *)field) {
                    break;
                }
                if (!first) {
                    FPutLit(", ", w);
                    indent(fmt, w);
                }
                first = false;
                
                TypeInfoPrint(fieldTI.type, field, fmt, w);
                field = (char *)field + fieldTI.type->size;
            }

            if (fmt.width >= 0) fmt.width -= 1;
            indent(fmt, w);
            FPutLit("}", w);
        }
    }
    if (fmt.width >= 0) fmt.width -= 1;
    indent(fmt, w);
    FPutLit("}", w);

    return NoError;
}
