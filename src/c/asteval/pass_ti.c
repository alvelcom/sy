// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "asteval/pass.h"

#include "core/reflection.h"

TYPE_INFO_PTR(Scope);
TYPE_INFO_SLICE(Scope,     Scopes,     .arrayOfPtrs = true);
TYPE_INFO_SLICE(VarDef,    VarDefs,  .arrayOfPtrs = true);
TYPE_INFO_SLICE(PipeInstance, PipeInstances, .arrayOfPtrs = true);
TYPE_INFO_SLICE(FuncCall,  FuncCalls, .arrayOfPtrs = true);
TYPE_INFO_SLICE(FuncDef,   FuncDefs, .arrayOfPtrs = true);

TYPE_INFO_SLICE(FuncRouter, FuncRouters);

static const Str scopeTypeStr[] = {
    [STGlobal] = S("Global"),
    [STFunc]   = S("Func"),
    [STPipe]   = S("Pipe"),
};
TYPE_INFO_ENUM(ScopeType, scopeTypeStr);

static const Str varTypeStr[] = {
    [VTGlobal]    = S("Global"),
    [VTLocal]     = S("Local"),
    [VTReference] = S("Ref"),
};
TYPE_INFO_ENUM(VarType, varTypeStr);

TYPE_INFO_FIELDS(Frame)
    TIFIELD(Frame, numLocalVars, &i32TI),
    TIFIELD(Frame, numHeapVars, &i32TI),
    TIFIELD(Frame, vars,     &VarDefsTI),
END_TYPE_INFO_FIELDS

TYPE_INFO_FIELDS(Scope)
    TIFIELD(Scope, type,     &ScopeTypeTI),
    TIFIELD(Scope, parent,   &PtrTI),
    TIFIELD(Scope, vars,     &VarDefsTI),
    TIFIELD(Scope, calls,    &FuncCallsTI),
    TIFIELD(Scope, pipes,    &PipeInstancesTI),
    TIFIELD(Scope, funcs,    &FuncDefsTI),
    TIFIELD(Scope, frame,    &FrameTI),
END_TYPE_INFO_FIELDS

TYPE_INFO_FIELDS(VarDef)
    TIFIELD(VarDef, name,  &StrTI),
    TIFIELD(VarDef, type,  &VarTypeTI),
    TIFIELD(VarDef, index, &i32TI),
    TIFIELD(VarDef, scope, &PtrTI),
    TIFIELD(VarDef, ref,   &PtrTI),
END_TYPE_INFO_FIELDS

TYPE_INFO_FIELDS(FuncCall)
    TIFIELD(FuncCall, exec,      &PtrTI),
    TIFIELD(FuncCall, plainArgs, &StrsTI),
    TIFIELD(FuncCall, router,    &PtrTI),
END_TYPE_INFO_FIELDS

TYPE_INFO_FIELDS(PipeInstance)
    TIFIELD(PipeInstance, scope, &ScopeTI),
END_TYPE_INFO_FIELDS

TYPE_INFO_FIELDS(FuncDef)
    TIFIELD(FuncDef, fullName, &StrTI),
    TIFIELD(FuncDef, names,    &StrsTI),
    TIFIELD(FuncDef, scope,    &ScopeTI),
    TIFIELD(FuncDef, func,     &PtrTI),
END_TYPE_INFO_FIELDS

TYPE_INFO_FIELDS(FuncRouter)
    TIFIELD(FuncRouter, name,   &StrTI),
    TIFIELD(FuncRouter, names,  &StrsTI),
    TIFIELD(FuncRouter, childs, &FuncRoutersTI),
    TIFIELD(FuncRouter, func,   &PtrTI),
END_TYPE_INFO_FIELDS
