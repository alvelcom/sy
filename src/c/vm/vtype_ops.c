// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/hash.h"

#include "ast/ast.h"

#include "vm/vtype_ops.h"
#include "vm/value_proto.h"

#include "vm/type_datetime_proto.h"
#include "vm/type_ip_proto.h"
#include "vm/type_list_proto.h"
#include "vm/type_maps_proto.h"
#include "vm/type_numbers_proto.h"
#include "vm/type_strs_proto.h"

typedef enum : u8 {
    OUnary = 0,
    OBinary = 1,
    OMutable = 2,
} OpType;

typedef union OpKey {
    u64 key;
    struct __attribute__((packed)) {
        OpType type  : 2;
        u16    op    : 14;
        u32    left  : 24;
        u32    right : 24;
    };
} OpKey;
static_assert(sizeof(OpKey) == 8);

typedef union Operation {
    UnaOperation una;
    BinOperation bin;
    MutOperation mut;
} Operation; 

typedef struct {
    OpKey     key;
    Operation op;
} OperationDefinition;

#define BIN(op_, t1, t2, fn) {  \
    .key = (OpKey){             \
        .type = OBinary,        \
        .op    = O ## op_,      \
        .left  = V ## t1,       \
        .right = V ## t2,       \
    },                          \
    .op.bin = fn                \
}

#define MUT(op_, t1, t2, fn) {  \
    .key = (OpKey){             \
        .type = OMutable,       \
        .op    = O ## op_,      \
        .left  = V ## t1,       \
        .right = V ## t2,       \
    },                          \
    .op.mut = fn                \
}

#define BIN_MUT(op_, t1, t2, fn) \
    BIN(op_, t1, t2, fn),        \
    MUT(op_, t1, t2, fn ## Mut)

static Error useRightMut(Zone *z, MemValue *m, Value CONSUME b) {
    MSet(m, b);
    return NoError;
}

static OperationDefinition opList[] = {
    /*
     * Numbers
     */

    // VInt
    BIN_MUT(Add,  Int, Int, addInt),
    BIN_MUT(Sub,  Int, Int, subInt),
    BIN_MUT(Mul,  Int, Int, mulInt),
    BIN_MUT(Div,  Int, Int, divInt),
    BIN_MUT(IDiv, Int, Int, idivInt),
    BIN_MUT(Mod,  Int, Int, modInt),
    BIN(    Eq,   Int, Int, eqInt),
    BIN(    NEq,  Int, Int, neqInt),
    BIN(    Lt,   Int, Int, ltInt),
    BIN(    LtE,  Int, Int, lteInt),
    BIN(    Gt,   Int, Int, gtInt),
    BIN(    GtE,  Int, Int, gteInt),
    BIN( Power,   Int, Int, powerInt),

    // VFloat
    BIN_MUT(Add,  Float, Float, addFloat),
    BIN_MUT(Sub,  Float, Float, subFloat),
    BIN_MUT(Mul,  Float, Float, mulFloat),
    BIN_MUT(Div,  Float, Float, divFloat),
    BIN_MUT(IDiv, Float, Float, idivFloat),
    BIN_MUT(Mod,  Float, Float, modFloat),
    BIN(    Eq,   Float, Float, eqFloat),
    BIN(    NEq,  Float, Float, neqFloat),
    BIN(    Lt,   Float, Float, ltFloat),
    BIN(    LtE,  Float, Float, lteFloat),
    BIN(    Gt,   Float, Float, gtFloat),
    BIN(    GtE,  Float, Float, gteFloat),
    BIN( Power,   Float, Float, powerFloatCast),

    // VInt & VFloat
    BIN_MUT(Add,  Int, Float, addFloatCast),
    BIN_MUT(Sub,  Int, Float, subFloatCast),
    BIN_MUT(Mul,  Int, Float, mulFloatCast),
    BIN_MUT(Div,  Int, Float, divFloatCast),
    BIN_MUT(IDiv, Int, Float, idivFloatCast),
    BIN_MUT(Mod,  Int, Float, modFloatCast),
    BIN(    Eq,   Int, Float, eqFloatCast),
    BIN(    NEq,  Int, Float, neqFloatCast),
    BIN(    Lt,   Int, Float, ltFloatCast),
    BIN(    LtE,  Int, Float, lteFloatCast),
    BIN(    Gt,   Int, Float, gtFloatCast),
    BIN(    GtE,  Int, Float, gteFloatCast),
    BIN( Power,   Int, Float, powerFloatCast),

    // VFloat & VInt
    BIN_MUT(Add,  Float, Int, addFloatCast),
    BIN_MUT(Sub,  Float, Int, subFloatCast),
    BIN_MUT(Mul,  Float, Int, mulFloatCast),
    BIN_MUT(Div,  Float, Int, divFloatCast),
    BIN_MUT(IDiv, Float, Int, idivFloatCast),
    BIN_MUT(Mod,  Float, Int, modFloatCast),
    BIN(    Eq,   Float, Int, eqFloatCast),
    BIN(    NEq,  Float, Int, neqFloatCast),
    BIN(    Lt,   Float, Int, ltFloatCast),
    BIN(    LtE,  Float, Int, lteFloatCast),
    BIN(    Gt,   Float, Int, gtFloatCast),
    BIN(    GtE,  Float, Int, gteFloatCast),
    BIN( Power,   Float, Int, powerFloatCast),

    MUT(Add, Null, Int,   useRightMut),
    MUT(Add, Null, Float, useRightMut),

    /*
     * Bool & NULL
     */
    BIN(Eq,  Bool, Bool, eqBool),
    BIN(NEq, Bool, Bool, neqBool),
    BIN(And, Bool, Bool, andBool),
    BIN(Or,  Bool, Bool, orBool),

    BIN(And, Bool, Null, VBoolNullAnd),
    BIN(And, Null, Bool, VBoolNullAnd),
    BIN(And, Null, Null, VBoolNullAnd),
    BIN(Or,  Bool, Null, VBoolNullOr),
    BIN(Or,  Null, Bool, VBoolNullOr),
    BIN(Or,  Null, Null, VBoolNullOr),

    /*
     * Strings
     */
    BIN(Eq,  IStr, IStr, vIStrEq),
    BIN(Eq,  IStr, Str,  VStrEq),
    BIN(Eq,  Str,  IStr, VStrEq),
    BIN(Eq,  Str,  Str,  VStrEq),
    BIN(NEq, IStr, IStr, VStrNEq),
    BIN(NEq, IStr, Str,  VStrNEq),
    BIN(NEq, Str,  IStr, VStrNEq),
    BIN(NEq, Str,  Str,  VStrNEq),

    BIN_MUT(Add, IStr, IStr, vStrAdd),
    BIN_MUT(Add,  Str, IStr, vStrAdd),
    BIN_MUT(Add, IStr,  Str, vStrAdd),
    BIN_MUT(Add,  Str,  Str, vStrAdd),

    /*
     * Time & Duration
     */
    BIN(Eq,  Time, Time, vTimeEq),
    BIN(NEq, Time, Time, vTimeNEq),

    BIN_MUT(Add, Duration, Duration, vDurationAdd),
    BIN(Add, Duration, Time,     vTimeDurationAdd),
    BIN(Add, Time,     Duration, vTimeDurationAdd),
    BIN(Sub, Duration, Duration, vDurationSub),
    BIN(Sub, Time,     Duration, vTimeDurationSub),
    BIN(Sub, Time,     Time,     vTimeSub),

    BIN(Mul, Duration, Float,    vDurationFloatMul),
    BIN(Mul, Duration, Int,      vDurationIntMul),
    BIN(Mul, Float,    Duration, vDurationFloatMul),
    BIN(Mul, Int,      Duration, vDurationIntMul),
    BIN(Div, Duration, Duration, vDurationDiv),
    BIN(IDiv,Duration, Duration, vDurationIDiv),
    BIN(Div, Duration, Float,    vDurationFloatDiv),
    BIN(Div, Duration, Int,      vDurationIntDiv),
    BIN(Div, Float,    Duration, vDurationFloatDiv),
    BIN(Div, Int,      Duration, vDurationIntDiv),

    /*
     * Network
     */
    BIN(Add, IP,    Int, vIPAddInt),
    BIN(Add, Int,   IP,  vIPAddInt),
    BIN(Sub, IP,    Int, vIPSubInt),
    BIN(Div, IP,    Int, vIPDivInt),
    BIN(Div, IPNet, Int, vIPDivInt),

    /*
     * Lists
     */
    MUT(    Add, Null, List, VListAddMut),
    BIN_MUT(Add, List, List, VListAdd),
    BIN(    Mul, List, Int,  vListMulInt),

    /*
     * Maps
     */
    BIN(Eq, OrderedMap, OrderedMap, vGenericMapEq),
    BIN(Eq, OrderedMap, Record,    vGenericMapEq),
    BIN(Eq, OrderedMap, Row,       vGenericMapEq),
    BIN(Eq, OrderedMap, HashMap,   vGenericMapEq),
    BIN(Eq, Record,    OrderedMap, vGenericMapEq),
    BIN(Eq, Record,    Record,     vGenericMapEq),
    BIN(Eq, Record,    Row,        vGenericMapEq),
    BIN(Eq, Record,    HashMap,    vGenericMapEq),
    BIN(Eq, Row,       OrderedMap, vGenericMapEq),
    BIN(Eq, Row,       Record,     vGenericMapEq),
    BIN(Eq, Row,       Row,        vGenericMapEq),
    BIN(Eq, Row,       HashMap,    vGenericMapEq),
    BIN(Eq, HashMap,   OrderedMap, vGenericMapEq),
    BIN(Eq, HashMap,   Record,     vGenericMapEq),
    BIN(Eq, HashMap,   Row,        vGenericMapEq),
    BIN(Eq, HashMap,   HashMap,    vGenericMapEq),

    BIN(NEq, OrderedMap, OrderedMap, vGenericMapNEq),
    BIN(NEq, OrderedMap, Record,    vGenericMapNEq),
    BIN(NEq, OrderedMap, Row,       vGenericMapNEq),
    BIN(NEq, OrderedMap, HashMap,   vGenericMapNEq),
    BIN(NEq, Record,    OrderedMap, vGenericMapNEq),
    BIN(NEq, Record,    Record,     vGenericMapNEq),
    BIN(NEq, Record,    Row,        vGenericMapNEq),
    BIN(NEq, Record,    HashMap,    vGenericMapNEq),
    BIN(NEq, Row,       OrderedMap, vGenericMapNEq),
    BIN(NEq, Row,       Record,     vGenericMapNEq),
    BIN(NEq, Row,       Row,        vGenericMapNEq),
    BIN(NEq, Row,       HashMap,    vGenericMapNEq),
    BIN(NEq, HashMap,   OrderedMap, vGenericMapNEq),
    BIN(NEq, HashMap,   Record,     vGenericMapNEq),
    BIN(NEq, HashMap,   Row,        vGenericMapNEq),
    BIN(NEq, HashMap,   HashMap,    vGenericMapNEq),

    BIN_MUT(Add, OrderedMap, OrderedMap, MapAdd),
    BIN_MUT(Add, OrderedMap, Record,    MapAdd),
    BIN_MUT(Add, OrderedMap, Row,       MapAdd),
    BIN_MUT(Add, OrderedMap, HashMap,   MapAdd),
    BIN_MUT(Add, Record,    OrderedMap, MapAdd),
    BIN_MUT(Add, Record,    Record,     MapAdd),
    BIN_MUT(Add, Record,    Row,        MapAdd),
    BIN_MUT(Add, Record,    HashMap,    MapAdd),
    BIN_MUT(Add, Row,       OrderedMap, MapAdd),
    BIN_MUT(Add, Row,       Record,     MapAdd),
    BIN_MUT(Add, Row,       Row,        MapAdd),
    BIN_MUT(Add, Row,       HashMap,    MapAdd),
    BIN_MUT(Add, HashMap,   OrderedMap, MapAdd),
    BIN_MUT(Add, HashMap,   Record,     MapAdd),
    BIN_MUT(Add, HashMap,   Row,        MapAdd),
    BIN_MUT(Add, HashMap,   HashMap,    MapAdd),
    MUT(    Add, Null,      OrderedMap, MapAddMut),
    MUT(    Add, Null,      Record,     MapAddMut),
    MUT(    Add, Null,      Row,        MapAddMut),
    MUT(    Add, Null,      HashMap,    MapAddMut),

};

/*
 * HashMap implementation
 */

#include "core/simd.h"
const u64 hashA = 1324052452;
const u64 hashB = 886015765;
static never_inline u64 PURE HashMapOpsHash(const OpKey *item) {
    return HashCombine(
        (u128){ item->key, hashA },
        (u128){ hashB, ~item->key }
    ).low;
}

static always_inline PURE bool HashMapOpsEqual(const OpKey *a, const OpKey *b) {
    return a->key == b->key;
}

static always_inline void HashMapOpsCopyKey(OpKey *dst, OpKey *src) {
    *dst = *src;
}

static always_inline void HashMapOpsItemFree(OpKey *key, Operation *op) {}

#define NAME  HashMapOps
#define KEY   OpKey
#define VALUE Operation
#include "core/hashmap.inc"

static const HashMapOps opsTable = NEW_STATIC_HASH_MAP(HashMapOps, ARRAY_LEN(opList));

/*
static void findGoodHashConstants() {
    for (;;) {
        hashA = rand();
        hashB = rand();
        HashMapOpsInit(opsTable);

        for (i32 i = 0; i < ARRAY_LEN(opList); i++) {
            OperationDefinition def = opList[i];
            *HashMapOpsUpdate(opsTable, &def.key) = def.op;
        }

        T2(isize, isize) stat = HashMapOpsStats(opsTable);
        if (stat._1 + stat._2 == 0) {
            HashMapOpsPrintStats(opsTable, StdOut);
            Printf("*%6lu/%-6lu: overflows = %zd, collisions = %zd\n", hashA, hashB, stat._1, stat._2);
            break;
        }
        HashMapOpsReset(opsTable);
    }
}
*/

static void __attribute__(( constructor )) init() {
    HashMapOpsInit(opsTable);
    for (i32 i = 0; i < ARRAY_LEN(opList); i++) {
        OperationDefinition def = opList[i];
        *HashMapOpsUpdate(opsTable, &def.key) = def.op;
    }
}

BinOperation LookupBinOperaton(u16 op, ValueType a, ValueType b) {
    OpKey key = { .type = OBinary, .op = op, .left = a, .right = b };
    Operation *found = HashMapOpsLookup(opsTable, &key);
    return found ? found->bin : NULL;
}

MutOperation LookupMutOperaton(u16 op, ValueType a, ValueType b) {
    OpKey key = { .type = OMutable, .op = op, .left = a, .right = b };
    Operation *found = HashMapOpsLookup(opsTable, &key);
    return found ? found->mut : NULL;
}
