// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/interface.h"
#include "core/str.h"

Error TypeInfoPrint(
    const TypeInfo *ti, const void *subj, struct Format fmt, Writer w
);

#define TYPE_INFO_OPAQUE_PTR(type)      \
    const TypeInfo type##TI = {         \
        .ifaceTI = &TITI,               \
        .selfTI = &type##TI,            \
        .size = sizeof(void *),         \
        .align = alignof(void *),       \
        .ptr = true,                    \
        .name = S(#type " *"),          \
    }

#define TYPE_INFO_PTR(type)             \
    const TypeInfo type##PtrTI = {      \
        .ifaceTI = &TITI,               \
        .selfTI = &type##PtrTI,         \
        .size = sizeof(void *),         \
        .align = alignof(void *),       \
        .name = S(#type " *"),          \
        .ptrTI = &type##TI              \
    }

#define TYPE_INFO_ENUM(type, mapping)   \
    const TypeInfo type##TI = {         \
        .ifaceTI = &TITI,               \
        .selfTI = &type##TI,            \
        .size = sizeof(type),           \
        .align = alignof(type),         \
        .name = S(#type),               \
        .enumMap = mapping,             \
        .enumSize =                     \
            sizeof(mapping)/sizeof(Str) \
    }

#define TYPE_INFO_IFACE(iface_)             \
    const TypeInfo iface_##TI = {           \
        .ifaceTI = &TITI,                   \
        .selfTI = &iface_##TI,              \
        .size = sizeof(Interface),          \
        .align = alignof(Interface),        \
        .iface = true,                      \
        .name = S(#iface_),                 \
        .maybeEmpty = true,                 \
    }

#define TYPE_INFO_EMPTY_IFACE(type)         \
    const TypeInfo type##EmptyTI = {        \
        .ifaceTI = &TITI,                   \
        .selfTI = &type##EmptyTI,           \
        .name = S(#type),                   \
        .maybeEmpty = true,                 \
    }

#define TYPE_INFO_ZERO(type, ...)           \
    const TypeInfo type##TI = {             \
        .ifaceTI = &TITI,                   \
        .selfTI = &type##TI,                \
        .name = S(#type), ##__VA_ARGS__     \
    }

#define TYPE_INFO_SLICE(type, slice_, ...)  \
    TYPE_INFO_PROTO(slice_);                \
    const TypeInfo slice_##TI = {           \
        .ifaceTI = &TITI,                   \
        .selfTI = &slice_##TI,              \
        .size = sizeof(slice_),             \
        .align = alignof(slice_),           \
        .name = S(#slice_),                 \
        .slice = true,                      \
        .fields = (TypeInfoField[]){        \
            TIFIELD(slice_, a, &type##TI,   \
                .deref = true,              \
                .array = true,              \
                .arraySizeI32 =             \
                    offsetof(slice_, len),  \
                ##__VA_ARGS__),             \
            TIFIELD(slice_, len, &i32TI),   \
            TIFIELD(slice_, cap, &i32TI),   \
            {}                              \
        }                                   \
    }

#define TYPE_INFO_(tiName, type)        \
    const TypeInfo tiName##TI = {       \
        .ifaceTI = &TITI,               \
        .selfTI = &tiName##TI,          \
        .size = sizeof(type),           \
        .align = alignof(type),         \
        .name = S(#type) 

#define TYPE_INFO_FIELDS(type) TYPE_INFO_FIELDS_(type, type)
#define TYPE_INFO_FIELDS_(tiName, type) \
    TYPE_INFO_(tiName, type),           \
        .fields = (TypeInfoField[]){

#define END_TYPE_INFO_FIELDS {}}};

#define TYPE_INFO(type, ...) TYPE_INFO_(type, type), .fields = (TypeInfoField[]){{}}, ## __VA_ARGS__ }

#define TIFIELD(s, f, ...) \
    {S(#f), sizeof(((s*)0)->f), offsetof(s, f), ##__VA_ARGS__}

TYPE_INFO_PROTO(i8);
TYPE_INFO_PROTO(u8);
TYPE_INFO_PROTO(i16);
TYPE_INFO_PROTO(u16);
TYPE_INFO_PROTO(i32);
TYPE_INFO_PROTO(u32);
TYPE_INFO_PROTO(i64);
TYPE_INFO_PROTO(u64);
TYPE_INFO_PROTO(isize);
TYPE_INFO_PROTO(usize);
TYPE_INFO_PROTO(char);
TYPE_INFO_PROTO(bool);
TYPE_INFO_PROTO(void);
TYPE_INFO_PROTO(Str);
TYPE_INFO_PROTO(ZStr);
TYPE_INFO_PROTO(Bytes);
TYPE_INFO_PROTO(InlineStr);
TYPE_INFO_PROTO(TypeInfo);
IMPLEMENT_PROTO(TI, CStrTI, char);
IMPLEMENT_PROTO(TI, InterfaceTI, Interface);

TYPE_INFO_PROTO(i32s);
TYPE_INFO_PROTO(i64s);
TYPE_INFO_PROTO(u32s);
TYPE_INFO_PROTO(u64s);
TYPE_INFO_PROTO(Strs);
TYPE_INFO_PROTO(CStrs);
TYPE_INFO_PROTO(Bytess);
TYPE_INFO_PROTO(Interfaces);
TYPE_INFO_PROTO(Empty);
TYPE_INFO_PROTO(CodeLocation);

extern const TypeInfo CStrTI;
extern const TypeInfo PtrTI;
extern const TypeInfo FuncTI;

