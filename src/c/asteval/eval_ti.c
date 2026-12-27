// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "asteval/eval.h"

#include "core/reflection.h"

TYPE_INFO_FIELDS(SelCache)
    TIFIELD(SelCache, preEvaluate, &i32sTI),
END_TYPE_INFO_FIELDS

TYPE_INFO(CmdRunner);
TYPE_INFO(ClosRunner);

TYPE_INFO_FIELDS(CoProcMod)
    TIFIELD(CoProcMod, cmd,      &InterfaceTI),
    TIFIELD(CoProcMod, location, &ValueTI),
END_TYPE_INFO_FIELDS

TYPE_INFO_FIELDS(HelpMod)
    TIFIELD(HelpMod, cmd, &InterfaceTI),
END_TYPE_INFO_FIELDS

TYPE_INFO_FIELDS(HoldMod)
    TIFIELD(HoldMod, cmd, &InterfaceTI),
END_TYPE_INFO_FIELDS

TYPE_INFO_FIELDS(HoldErrMod)
    TIFIELD(HoldErrMod, cmd, &InterfaceTI),
END_TYPE_INFO_FIELDS

TYPE_INFO_FIELDS(IgnoreMod)
    TIFIELD(IgnoreMod, cmd, &InterfaceTI),
END_TYPE_INFO_FIELDS

TYPE_INFO_FIELDS(MergeMod)
    TIFIELD(MergeMod, cmd, &InterfaceTI),
END_TYPE_INFO_FIELDS

TYPE_INFO_FIELDS(MuteMod)
    TIFIELD(MuteMod, cmd, &InterfaceTI),
END_TYPE_INFO_FIELDS

TYPE_INFO_FIELDS(NoErrMod)
    TIFIELD(NoErrMod, cmd, &InterfaceTI),
END_TYPE_INFO_FIELDS

TYPE_INFO_FIELDS(NoOutMod)
    TIFIELD(NoOutMod, cmd, &InterfaceTI),
END_TYPE_INFO_FIELDS

TYPE_INFO_FIELDS(TimeMod)
    TIFIELD(TimeMod, cmd, &InterfaceTI),
END_TYPE_INFO_FIELDS

TYPE_INFO_FIELDS(ToErrMod)
    TIFIELD(ToErrMod, cmd, &InterfaceTI),
END_TYPE_INFO_FIELDS

TYPE_INFO_FIELDS(TryMod)
    TIFIELD(TryMod, cmd, &InterfaceTI),
END_TYPE_INFO_FIELDS

TYPE_INFO_FIELDS(OKMod)
    TIFIELD(OKMod, cmd, &InterfaceTI),
END_TYPE_INFO_FIELDS

TYPE_INFO_FIELDS(FailsMod)
    TIFIELD(FailsMod, cmd, &InterfaceTI),
END_TYPE_INFO_FIELDS

TYPE_INFO_FIELDS(PipeRunner)
    TIFIELD(PipeRunner, copyStack, &i32sTI),
END_TYPE_INFO_FIELDS

TYPE_INFO_FIELDS(AssignExpands)
    TIFIELD(AssignExpands, left,  &u32sTI),
    TIFIELD(AssignExpands, right, &u32sTI),
END_TYPE_INFO_FIELDS

