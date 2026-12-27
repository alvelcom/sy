// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "core/hash.h"

#include "vm/command.h"
#include "vm/type_error.h"
#include "vm/type_coproc.h"

#include "vm/command_proto.h"
#include "vm/value_proto.h"

#include "vm/type_accessors_proto.h"
#include "vm/type_coproc_proto.h"
#include "vm/type_datetime_proto.h"
#include "vm/type_error_proto.h"
#include "vm/type_fd_proto.h"
#include "vm/type_ip_proto.h"
#include "vm/type_list_proto.h"
#include "vm/type_maps_proto.h"
#include "vm/type_numbers_proto.h"
#include "vm/type_pipe_proto.h"
#include "vm/type_ranges_proto.h"
#include "vm/type_streams_proto.h"
#include "vm/type_strs_proto.h"
#include "vm/type_table_proto.h"
#include "vm/type_version_proto.h"

// vim: nowrap

#define ValueTypeTabWithDefaults(...)   \
    (ValueTypeTab){                     \
        .Format = formatTrap,           \
        .Pretty = prettyTrap,           \
        .ToJSON = toJSONTrap,           \
        .Hash = hashDefault,            \
        .Equal = equalDefault,          \
        .Compare = compareDefault,      \
        .Len = lenTrap,                 \
        .In  = inTrap,                  \
        .Index = indexTrap,             \
        .Slice = sliceTrap,             \
        .IndexTake = indexTakeTrap,     \
        .IndexUpdate = indexUpdateTrap, \
        .SliceSet = sliceSetTrap,       \
        .Append = appendTrap,           \
        .Iterate = iterateTrap,         \
        .MkKVIterator = mkKVItTrap,     \
        __VA_ARGS__                     \
    }

static COLD __attribute__((noreturn)) void unexpectedIface(Value v, Str funcName) {
    Error err = AS(v, Error);
    if (err.tab) {
        Panicf(
            "VTypeTab(_)->%s: "
            "can't be called, because the provided value is an error: "
            "%w",
             funcName, err
        );
    }
    Panicf("VTypeTab(_)->%s: can't be called on an interface of type %T", funcName, UnpackIface(v));
}

static COLD __attribute__((noreturn)) void vTabTrap(Value v, Str funcName) {
    if (VType(v) == (ValueType)VTIface) {
        unexpectedIface(v, funcName);
    }
    ValueTypeTab *tab = VTypeTab(v);
    Panicf("type %q doesn't have the %q method", tab->name, funcName);
}

static COLD Error vTabError(Value v, Str funcName) {
    if (VType(v) == (ValueType)VTIface) {
        unexpectedIface(v, funcName);
    }
    ValueTypeTab *tab = VTypeTab(v);
    return Errorf("trap", "type %q doesn't have the %q method", tab->name, funcName);
}

static COLD Value vTabValue(Value v, Str funcName) {
    return PackIface(vTabError(v, funcName));
}

static COLD Error formatTrap(Value in, struct Format f, Writer w) { vTabTrap(in, S("Format")); }
static COLD Error prettyTrap(Value in, RichBlock b)               { vTabTrap(in, S("Pretty")); }
static COLD Error toJSONTrap(Value in, Writer w)                  { vTabTrap(in, S("ToJSON")); }
static COLD isize lenTrap   (Value in)                            { vTabTrap(in, S("Len")); }

static COLD KVIterator mkKVItTrap(Value CONSUME in, KVIteratorSpace *it) { vTabTrap(in, S("MkKVIterator")); }

static COLD Value inTrap      (Value in, Value el)                    { return vTabValue(in, S("In")); }
static COLD Error iterateTrap (Value CONSUME in, ValueIterator it)    { VRelease(in); return vTabError(in, S("Iterate")); }
static COLD Value sliceTrap(Value CONSUME in, Value begin, Value end) { VRelease(in); return vTabValue(in, S("Slice")); }
static COLD Value indexTakeTrap(Value in, isize index)                { return vTabValue(in, S("IndexTake")); }
static COLD MemValuePtr appendTrap(Zone *, MemValue *in, Error *err)  { *err = vTabError(in->v, S("Append")); return NULL; }

static COLD Value sliceSetTrap(
    Zone *z, Value CONSUME in, Value begin, Value end, Value CONSUME list
) {
    VRelease(in);
    VRelease(list);
    return vTabValue(in, S("SliceSet"));
}

static COLD MemValuePtr indexUpdateTrap(Zone *, MemValue *in, Value CONSUME index, Error *err) {
    VRelease(index);
    *err = vTabError(in->v, S("IndexUpdate"));
    return NULL;
}

static u128 hashDefault(Value in, u128 chain) {
    if (in.tag >= VTRef) {
        vTabTrap(in, S("Hash"));
    }
    return Hash128(in.data128, chain);
}
static u128 hashDefaultRef(Value in, u128 chain) {
    return Hash128(
        (u128){ VType(in), (uintptr_t)VStored(in) },
        chain
    );
}
static bool equalDefault(Value a, Value b) {
    if (a.tag >= VTRef) {
        vTabTrap(a, S("Equal"));
    }
    return a.data64[0] == b.data64[0] && a.data64[1] == b.data64[1];
}

static i8 compareTrap   (Value a, Value b) { vTabTrap(a, S("Compare")); }
static i8 compareDefault(Value a, Value b) {
    if (a.tag != VTPlain) {
        vTabTrap(a, S("Compare"));
    }
    return CLAMP((i64)a.data64[1] - (i64)b.data64[1], (i64)-1, (i64)1);
}
static i8 compareDefaultRef(Value a, Value b) {
    return CMP((uintptr_t)VStored(a), (uintptr_t)VStored(b));
}
bool VTabHasCompare(const ValueTypeTab *tab) {
    return tab && tab->Compare != compareTrap;
}
bool VTabHasEqual(const ValueTypeTab *tab) {
    return tab && tab->Equal != equalDefault;
}

static Value indexTrap(Value CONSUME in, Value index) { 
    return vTabValue(in, S("Index"));
}

bool VTabHasLen(const ValueTypeTab *tab) {
    return tab && tab->Len != lenTrap;
}
bool VTabHasIndexTake(const ValueTypeTab *tab) {
    return tab && tab->Len != lenTrap && tab->IndexTake != indexTakeTrap;
}
bool VTabHasIndexUpdate(const ValueTypeTab *tab) {
    return tab && tab->IndexUpdate != indexUpdateTrap;
}
bool VTabHasIterate(const ValueTypeTab *tab) {
    return tab && tab->Iterate != iterateTrap;
}
bool VTabHasMkKVIterator(const ValueTypeTab *tab) {
    return tab && tab->MkKVIterator != mkKVItTrap;
}

IMPLEMENT_PROTO(Freer, VHashMapFreer,       Stored);
IMPLEMENT_PROTO(Freer, VHashMapFreerDec,    Stored);
IMPLEMENT_PROTO(Freer, VOrderedMapFreer,    Stored);
IMPLEMENT_PROTO(Freer, VOrderedMapFreerDec, Stored);
IMPLEMENT_PROTO(Freer, VFDFreer,            Stored);
IMPLEMENT_PROTO(Freer, VFDFreerDec,         Stored);
IMPLEMENT_PROTO(Freer, VStreamFreer,        Stored);
IMPLEMENT_PROTO(Freer, VStreamFreerDec,     Stored);

static const ValueTypeTab valueTypes[] = {

    [VNull] = ValueTypeTabWithDefaults(
        .name   = S("Null"),
        .Format = vNullFormat,
        .ToJSON = vNullToJSON,
        .Pretty = vNullPretty,
        .Len    = vNullLen,
        .Append = vNullAppend,
        .IndexUpdate = vOrderedMapIndexUpdate,
        .Iterate = vNullIterate,
        .MkKVIterator = vNullMkKVIterator,
    ),

    [VTIface] = ValueTypeTabWithDefaults(
        .name = S("<interface>"),
        .Format = ifaceFormat,
        .Pretty = ifacePretty,
    ),

    [0x03] = ValueTypeTabWithDefaults(.name = S("<reserved 0x03>")),
    [0x04] = ValueTypeTabWithDefaults(.name = S("<illegal VTRef>")),
    [0x05] = ValueTypeTabWithDefaults(.name = S("<reserved 0x05>")),
    [0x06] = ValueTypeTabWithDefaults(.name = S("<reserved 0x06>")),
    [0x07] = ValueTypeTabWithDefaults(.name = S("<reserved 0x07>")),
    [0x08] = ValueTypeTabWithDefaults(.name = S("<reserved 0x08>")),
    [0x09] = ValueTypeTabWithDefaults(.name = S("<reserved 0x09>")),
    [0x0a] = ValueTypeTabWithDefaults(.name = S("<reserved 0x0a>")),
    [0x0b] = ValueTypeTabWithDefaults(.name = S("<reserved 0x0b>")),
    [0x0c] = ValueTypeTabWithDefaults(.name = S("<reserved 0x0c>")),
    [0x0d] = ValueTypeTabWithDefaults(.name = S("<reserved 0x0d>")),
    [0x0e] = ValueTypeTabWithDefaults(.name = S("<reserved 0x0e>")),
    [0x0f] = ValueTypeTabWithDefaults(.name = S("<reserved 0x0f>")),

    [VIStr] = ValueTypeTabWithDefaults(
        .name   = S("IStr"),
        .Hash   = VStrHash,
        .Equal  = vIStrEqual,
        .Compare = VStrCompare,
        .Format = VStrFormat,
        .Pretty = VStrPretty,
        .ToJSON = VIStrToJSON,
        .In     = vStrIn,
    ),

    [VStr] = ValueTypeTabWithDefaults(
        .name   = S("Str"),
        .Hash   = VStrHash,
        .Equal  = VStrEqual,
        .Compare = VStrCompare,
        .Format = VStrFormat,
        .Pretty = VStrPretty,
        .ToJSON = VStrToJSON,
        .In     = vStrIn,
    ),

    [VXStr] = ValueTypeTabWithDefaults(
        .name   = S("XStr"),
        .Hash   = VStrHash,
        .Equal  = VStrEqual,
        .Compare = VStrCompare,
        .Format = VStrFormat,
        .Pretty = VStrPretty,
        .ToJSON = VXStrToJSON,
        .In     = vStrIn,
    ),

    [VList] = ValueTypeTabWithDefaults(
        .name    = S("List"),
        .Len     = VListLen,
        .Compare = vGenericListCompare,
        .In      = vListIn,
        .Hash    = vListHash,
        .Equal   = vListEqual,
        .Format  = vListFormat,
        .Pretty  = vListPretty,
        .ToJSON  = vListToJSON,
        .Iterate = VListIterate,

        .Index       = vListIndex,
        .IndexTake   = vListIndexTake,
        .IndexUpdate = vListIndexUpdate,
        .Append      = vListAppend,
        .Slice       = vListSlice,
        .SliceSet    = vListSliceSet
    ),

    [VTable] = ValueTypeTabWithDefaults(
        .name = S("Table"),
        .Len = vTableLen,
        .Index = vTableIndex,
        .IndexTake = vTableIndexTake,
        .Slice = vTableSlice,
        .ToJSON = vGenericListToJSON,
        .Format  = vGenericListFormat,
        .Pretty  = vGenericListPretty,
        .Iterate = vTableIterate
    ),

    [VBool] = ValueTypeTabWithDefaults(
        .name = S("Bool"),
        .Format = vBoolFormat,
        .Pretty = vBoolPretty,
        .ToJSON = vBoolToJSON,
        .Compare = vBoolCompare,
    ),

    [VInt] = ValueTypeTabWithDefaults(
        .name = S("Int"),
        .Equal = vIntEqual,
        .Format = vIntFormat,
        .Pretty = vIntPretty,
        .ToJSON = vIntToJSON,
        .Compare = vIntCompare,
    ),

    [VFloat] = ValueTypeTabWithDefaults(
        .name = S("Float"),
        .Format = vFloatFormat,
        .ToJSON = vFloatToJSON,
        .Pretty = vFloatPretty,
        .Compare = vFloatCompare,
    ),

    [VIntRange] = ValueTypeTabWithDefaults(
        .name = S("IntRange"),
        .Hash = vIntRangeHash,
        .Format = vIntRangeFormat,
        .Pretty = vIntRangePretty,
        .ToJSON = vGenericListToJSON,
        .Iterate = vIntRangeIterate,
        .Len = vIntRangeLen,
        .In  = vIntRangeIn,
        .Index = vIntRangeIndex,
        .IndexTake = vIntRangeIndexTake,
        .Slice = vIntRangeSlice,
    ),

    [VTime] = ValueTypeTabWithDefaults(
        .name = S("Time"),
        .Format = vTimeFormat,
        .Pretty = vTimePretty,
        .ToJSON = vTimeToJSON,
        .Compare = compareDefault,
    ),
    [VDuration] = ValueTypeTabWithDefaults(
        .name = S("Duration"),
        .Format = vDurationFormat,
        .Pretty = vDurationPretty,
        .ToJSON = vDurationToJSON,
        .Compare = compareDefault,
    ),

    [VIP] = ValueTypeTabWithDefaults(
        .name = S("IP"),
        .Format = vIPFormat,
        .Pretty = vIPPretty,
        .Compare = compareDefault,
    ),

    [VIPNet] = ValueTypeTabWithDefaults(
        .name = S("IPNet"),
        .Format = vIPNetFormat,
        .Pretty = vIPNetPretty,
        .Compare = compareDefault,
        .In = vIPNetIn,
    ),

    [VVersion] = ValueTypeTabWithDefaults(
        .name = S("Version"),
        .Hash = vVersionHash,
        .Format = vVersionFormat,
        .ToJSON = vVersionToJSON,
        .Pretty = vVersionPretty,
        .Compare = vVersionCompare,
        .Index = vVersionIndex,
        .IndexSet = vVersionIndexSet,
    ),

    [VRow] = ValueTypeTabWithDefaults(
        .name = S("Row"),
        .Len = vRowLen,
        .Hash = vGenericMapHash,
        .Format = vGenericMapFormat,
        .ToJSON = vGenericMapToJSON,
        .Equal = vGenericMapEqual,
        .Compare = vGenericMapCompare,
        .Pretty = vGenericMapPretty,
        .MkKVIterator = vRowMkKVIterator,
        .Index = vRowIndex,
    ),

    [VOrderedMap] = ValueTypeTabWithDefaults(
        .name = S("OrderedMap"),
        .Len = vOrderedMapLen,
        .Hash = vGenericMapHash,
        .Format = vGenericMapFormat,
        .ToJSON = vGenericMapToJSON,
        .Equal = vGenericMapEqual,
        .Compare = vGenericMapCompare,
        .Pretty = vGenericMapPretty,
        .MkKVIterator = vOrderedMapMkKVIterator,
        .In = vOrderedMapIn,
        .Index = vOrderedMapIndex,
        .IndexUpdate = vOrderedMapIndexUpdate,
        .Freer = &VOrderedMapFreer,
        .FreerDec = &VOrderedMapFreerDec,
    ),

    [VHashMap] = ValueTypeTabWithDefaults(
        .name = S("HashMap"),
        .Len = VHashMapLen,
        .Hash = vGenericMapHash,
        .Format = vGenericMapFormat,
        .ToJSON = vGenericMapToJSON,
        .Equal = vGenericMapEqual,
        .Compare = vGenericMapCompare,
        .Pretty = vGenericMapPretty,
        .MkKVIterator = vHashMapMkKVIterator,
        .In = vHashMapIn,
        .Index = VHashMapIndex,
        .IndexUpdate = VHashMapIndexUpdate,
        .Freer = &VHashMapFreer,
        .FreerDec = &VHashMapFreerDec,
    ),

    [VRecordType] = ValueTypeTabWithDefaults(
        .name = S("RecordType"),
        .Len = vRecordTypeLen,
    ),

    [VRecord] = ValueTypeTabWithDefaults(
        .name = S("Record"),
        .Hash = vGenericMapHash,
        .Format = vGenericMapFormat,
        .ToJSON = vGenericMapToJSON,
    ),

    [VAccessor] = ValueTypeTabWithDefaults(
        .name = S("Accessor"),
        .Hash = vAccessorHash,
        .Format = vAccessorFormat,
        .Pretty = vAccessorPretty,
        .ToJSON = vGenericStrToJSON,
    ),

    [VIndexAccessor] = ValueTypeTabWithDefaults(
        .name = S("IndexAccessor"),
        .Format = vAccessorFormat,
        .Pretty = vAccessorPretty,
        .ToJSON = vGenericStrToJSON,
    ),

    [VIndexIntAccessor] = ValueTypeTabWithDefaults(
        .name = S("IndexIntAccessor"),
        .Format = vAccessorFormat,
        .Pretty = vAccessorPretty,
        .ToJSON = vGenericStrToJSON,
    ),

    [VSliceAccessor] = ValueTypeTabWithDefaults(
        .name = S("SliceAccessor"),
        .Format = vAccessorFormat,
        .Pretty = vAccessorPretty,
        .ToJSON = vGenericStrToJSON,
    ),

    [VFieldAccessor] = ValueTypeTabWithDefaults(
        .name = S("FieldAccessor"),
        .Format = vAccessorFormat,
        .Pretty = vAccessorPretty,
        .ToJSON = vGenericStrToJSON,
    ),

    [VFormatAccessor] = ValueTypeTabWithDefaults(
        .name = S("FormatAccessor"),
        .Format = vAccessorFormat,
        .Pretty = vAccessorPretty,
        .ToJSON = vGenericStrToJSON,
    ),

    [VReFormatAccessor] = ValueTypeTabWithDefaults(
        .name = S("ReFormatAccessor"),
        .Format = vAccessorFormat,
        .Pretty = vAccessorPretty,
        .ToJSON = vGenericStrToJSON,
    ),

    [VError] = ValueTypeTabWithDefaults(
        .name = S("Error"),
        .Format = vErrorFormat,
        .Pretty = vErrorPretty,
        .Hash = vGenericFormatHash,
        .ToJSON = vGenericStrToJSON,
    ),
    [VStaticError] = ValueTypeTabWithDefaults(
        .name = S("StaticError"),
        .Format = vStaticErrorFormat,
        .Pretty = vStaticErrorPretty,
        .Hash = vGenericFormatHash,
        .ToJSON = vGenericStrToJSON,
    ),

    [VFD] = ValueTypeTabWithDefaults(
        .name = S("FileDescriptor"),
        .Format = vFDFormat,
        .Pretty = vFDPretty,
        .ToJSON = vGenericStrToJSON,
        .Hash = vFDHash,
        .Compare = vFDCompare,
        .Close = vFDClose,
        .AsSink = vFDAsSink,
        .AsSource = vFDAsSource,
        .Freer = &VFDFreer,
        .FreerDec = &VFDFreerDec,
    ),

    [VPipe] = ValueTypeTabWithDefaults(
        .name = S("Pipe"),
        .Format = vPipeFormat,
        .Pretty = vPipePretty,
        .ToJSON = vGenericStrToJSON,
        .Hash = vPipeHash,
        .Compare = vPipeCompare,
        .Index = vPipeIndex,
        .Close = vPipeClose,
        .AsSink = vPipeAsSink,
        .AsSource = vPipeAsSource,
    ),

    [VSource] = ValueTypeTabWithDefaults(
        .name = S("Source"),
        .Format = vStreamFormat,
        .Pretty = vStreamPretty,
        .ToJSON = vGenericStrToJSON,
        .Hash = hashDefaultRef,
        .Compare = compareDefaultRef,
        .Close = vStreamClose,
        .AsSource = vSourceAsSource,
        .Freer = &VStreamFreer,
        .FreerDec = &VStreamFreerDec,
    ),

    [VSink] = ValueTypeTabWithDefaults(
        .name = S("Sink"),
        .Format = vStreamFormat,
        .Pretty = vStreamPretty,
        .ToJSON = vGenericStrToJSON,
        .Hash = hashDefaultRef,
        .Compare = compareDefaultRef,
        .Close = vStreamClose,
        .AsSink = vSinkAsSink,
        .Freer = &VStreamFreer,
        .FreerDec = &VStreamFreerDec,
    ),

    [VCoProc] = ValueTypeTabWithDefaults(
        .name = S("CoProc"),
        .Format = vCoProcFormat,
        .Pretty = vCoProcPretty,
        .ToJSON = vGenericStrToJSON,
        .Hash = hashDefaultRef,
        .Compare = compareDefaultRef,
        .Index = vCoProcIndex,
        .Close = vCoProcClose,
        .AsSource = vCoProcAsSource,
        .AsSink = vCoProcAsSink,
        .Freer = &VCoProcFreer,
        .FreerDec = &VCoProcFreerDec,
    ),


    [VDir] = ValueTypeTabWithDefaults(
        .name = S("Dir")
    ),

    [VWrapCmd] = ValueTypeTabWithDefaults(
        .name = S("WrapCmd"),
        .Format = vWrapCmdFormat,
        .Pretty = vWrapCmdPretty,
        .ToJSON = vGenericStrToJSON,
    ),

    [VClosure] = ValueTypeTabWithDefaults(
        .name = S("Closure"),
        .Format = vClosureFormat,
        .Pretty = vClosurePretty,
        .ToJSON = vGenericStrToJSON,
    ),

    [VHeapFrame] = ValueTypeTabWithDefaults(
        .name = S("HeapFrame")
    ),

    [VSavedFrame] = ValueTypeTabWithDefaults(
        .name = S("SavedFrame"),
    ),

    [VSavedSelector] = ValueTypeTabWithDefaults(
        .name = S("SavedSelector"),
    ),

    [VExpand] = ValueTypeTabWithDefaults(
        .name = S("Expand")
    ),

    [VEnd] = ValueTypeTabWithDefaults(
        .name = S("End")
    ),


    [VBuiltinLocation] = ValueTypeTabWithDefaults(
        .name = S("BuiltinLocation")
    ),

    [VSourceRange] = ValueTypeTabWithDefaults(
        .name = S("SourceRange")
    ),

    [VBadType] = ValueTypeTabWithDefaults(
        .name = S("BAD")
    )
};

const ValueTypeTabs BuiltinValueTypes = {
    (ValueTypeTab *)valueTypes, ARRAY_LEN(valueTypes)
};

// vim: nowrap
