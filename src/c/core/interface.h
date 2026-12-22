// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "core/prelude.h"
#include "core/struct_format.h"

#define INTERFACE_PROTO(iface)              \
    typedef struct iface##Tab iface##Tab;   \
    typedef struct iface {                  \
        const iface##Tab *tab;              \
        void *self;                         \
    } iface;                                \
    extern const TypeInfo iface##TI;

#define CUSTOM_INTERFACE_PROTO(iface, slf)  \
    typedef struct iface##Tab iface##Tab;   \
    typedef struct iface {                  \
        const iface##Tab *tab;              \
        slf self;                           \
    } iface;                                \
    extern const TypeInfo iface##TI

#define INTERFACE_METHODS(iface)   \
    struct ALIGN16 iface##Tab {    \
        const TypeInfo *ifaceTI;   \
        const TypeInfo *selfTI;

#define INTERFACE(iface)           \
    INTERFACE_PROTO(iface);        \
    INTERFACE_METHODS(iface)

#define END_INTERFACE };

#define IMPLEMENT_PROTO(iface, name, type)      \
    typedef iface __##name##Iface;              \
    typedef type *__##name##Self;               \
    const extern iface##Tab name

#define IMPLEMENT_CUSTOM(iface, name, type)    \
    const iface##Tab name = {                  \
        .ifaceTI = &iface##TI,

#define IMPLEMENT(iface, type)                 \
    IMPLEMENT_CUSTOM(iface, type##iface, type) \
        .selfTI    = &type##TI,

#define END_IMPLEMENT };

#define MkFunc(iface, func, self_)              \
    ((iface){                                   \
        .tab = ({                               \
            static const iface##Tab funcTab = { \
                .ifaceTI = &iface##TI,          \
                .selfTI  = 0,                   \
                (func),                         \
            };                                  \
            &funcTab;                           \
        }),                                     \
        .self = (self_)                         \
    })

#define MkFuncEx(iface, func, selfType, self_)  \
    ((iface){                                   \
        .tab = &(const iface##Tab){      \
            .ifaceTI = &iface##TI,              \
            .selfTI  = &selfType##TI,           \
            (func)                              \
        },                                      \
        .self = (self_)                         \
    })


#define ICALL(iface, method, ...) ({                                    \
    auto _icall_iface = (iface);                                        \
    if (unlikely(!_icall_iface.tab)) {                                  \
        PANICF("ICALL(%zs, %zs, ...): can't call NULL interface",       \
            #iface, #method);                                           \
    }                                                                   \
    auto _icall_method = _icall_iface.tab->method;                      \
    if (unlikely(!_icall_method)) {                                     \
        PANICF("ICALL(%zs, %zs, ...): can't call unimplemented method", \
            #iface, #method);                                           \
    }                                                                   \
    _icall_method(_icall_iface.self, ##__VA_ARGS__);                    \
})

#define RETURN_TAILCALL(iface, method, ...) do {                        \
    auto _ret_iface = (iface);                                          \
    if (unlikely(!_ret_iface.tab)) {                                    \
        PANICF("ICALL(%zs, %zs, ...): can't call NULL interface",       \
            #iface, #method);                                           \
    }                                                                   \
    auto _ret_method = _ret_iface.tab->method;                          \
    if (unlikely(!_ret_method)) {                                       \
        PANICF("ICALL(%zs, %zs, ...): can't call unimplemented method", \
            #iface, #method);                                           \
    }                                                                   \
    MUST_TAIL return _ret_method(_ret_iface.self, ##__VA_ARGS__);       \
} while(0)

#define WCALL(iface, method, ...) ({                            \
    typeof(iface) _wcall_iface = (iface);                       \
    assert(likely(_wcall_iface.tab));                           \
    assert(likely(_wcall_iface.tab->method));                   \
    _wcall_iface.tab->method(_wcall_iface, ##__VA_ARGS__);      \
})

#define SI2I(in, target) ({                         \
    typeof(in) _input = (in);                             \
    target _output = {};                            \
    if (_input.tab &&                               \
        _input.tab->ifaceTI == &target##TI          \
    ) {                                             \
        _output.tab = (target##Tab *)_input.tab;    \
        _output.self = _input.self;                 \
    }                                               \
    _output;                                        \
})

#define I2SI(in) ({                                 \
    typeof(in) _input = (in);                             \
    (Interface){                                    \
        .tab = (const void *)_input.tab,            \
        .self = (void *)_input.self                 \
    };                                              \
})

#define I2T(in, target) ({                          \
    typeof(in) _in = (in);                                \
    ((void *)_in.tab == (void *)&(target))          \
        ? (__##target##Self)_in.self : NULL;        \
})

// redefined in vm/value.h to provide convinient way to work with values
#define AS(in, targetInterface) SI2I(in, targetInterface)
#define IS(in, targetInterface) (!!AS(in, targetInterface).tab)
#define CAST(in, targetTI)      I2T(in, targetTI)

#define MUST_CAST(in, targetTI) ({                      \
    auto _cast_out = CAST(in, targetTI);                \
    if (unlikely(_cast_out == NULL)) {                  \
        PANICF(                                         \
            "%zs of type %t can't be casted to %zs",    \
            "" #in, (in), #targetTI                     \
        );                                              \
    }                                                   \
    _cast_out;                                          \
})

// ensure that `value`'s type is compatible with `typ`
#define ENSURE_TYPE(typ, value)                         \
    _Generic((typ)0, typeof(value): (value)) 

#define ENSURE_TYPE_UNQUAL(typ, value)                  \
    _Generic((typ)0, typeof_unqual(*(value)) *: (value)) 

#define MkIface(name, ...)                                  \
    ((__##name##Iface){                                     \
        &name,                                              \
        (void *)ENSURE_TYPE(__##name##Self, (__VA_ARGS__))  \
    })
#define MkIfaceUnqual(name, ...)                            \
    ((__##name##Iface){                                     \
        &name,                                              \
        (void *)ENSURE_TYPE_UNQUAL(__##name##Self, (__VA_ARGS__))  \
    })
#define MkSIface(name, self) I2SI(MkIface(name, self))

typedef struct TypeInfo TypeInfo;

struct ALIGN32 InterfaceTab {
    // every interface tab must start with this two
    const TypeInfo *ifaceTI;
    const TypeInfo *selfTI;

    // more stuff in the actual tab-type
};

typedef struct ALIGN16 Interface {
    const struct InterfaceTab *tab;
    union {
        void *self;
        isize data;
    };
} Interface;

DEFINE_SLICE(Interface, Interfaces);

INTERFACE(Freer)
    void (*Free)(void *self); // should be called exactly once
END_INTERFACE

#define FREE(iface)                             \
    do {                                        \
        auto _iface = (iface);                  \
        if (_iface.tab && _iface.tab->Free) {   \
            ICALL(_iface, Free);                \
        }                                       \
    } while (0)

DEFINE_TUPLE2(int, Freer);
DEFINE_SLICE(Freer, Freers);

CUSTOM_INTERFACE_PROTO(Writer, Bytes *); // defined in core/io.h
CUSTOM_INTERFACE_PROTO(Reader, Bytes *); // defined in core/io.h
INTERFACE_PROTO(Error);                  // defined in core/error.h
INTERFACE_PROTO(Doc);                    // defined in richtext/doc.h
DEFINE_SLICE(Error, Errors);

INTERFACE(Job)
    Error (*Do)(void *self);
END_INTERFACE
DEFINE_SLICE(Job, Jobs);

typedef struct {
    const Str name;
    const usize size;
    const usize offset;
    const TypeInfo *type;
    const usize arraySizeI32;
    const usize arraySizeU32;
    const usize arraySizeU16;

    const bool deref : 1;
    const bool array : 1;
    const bool arrayOfPtrs: 1;
} TypeInfoField;

typedef struct ALIGN16 TypeInfo {
    // TypeInfo may serve as a Tab for the TI interface, hence this two fields
    const TypeInfo *ifaceTI;
    const TypeInfo *selfTI;

    Str name;
    u16 size, align;

    bool maybeEmpty : 1;
    bool ptr        : 1;
    bool iface      : 1;
    bool slice      : 1;

    const TypeInfo      *ptrTI;
    const TypeInfoField *fields;

    const Str *enumMap;
    isize      enumSize;         

    Error (*Format)(void *self, struct Format fmt, Writer w);
} TypeInfo;

typedef struct ALIGN16 TI {
    const TypeInfo *tab;
    void *self;
} TI;
typedef TypeInfo TITab;
extern const TypeInfo TITI;

#define TYPE_INFO_PROTO(type) IMPLEMENT_PROTO(TI, type ## TI, type)

#define IfaceEq(a, b) ((a).tab == (b).tab && (a).self == (b).self)
