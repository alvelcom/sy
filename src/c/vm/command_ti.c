// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "vm/command.h"

#include "core/reflection.h"

TYPE_INFO_IFACE(Cmd);
TYPE_INFO_IFACE(FmtCmd);

TYPE_INFO_FIELDS(CmdName)
    TIFIELD(CmdName, name, &StrTI),
    TIFIELD(CmdName, cmd,  &CmdTI),
END_TYPE_INFO_FIELDS
TYPE_INFO_SLICE(CmdName, CmdNames);

TYPE_INFO_FIELDS(CmdRouter)
    TIFIELD(CmdRouter, name,     &StrTI),
    TIFIELD(CmdRouter, summary,  &StrTI),
    TIFIELD(CmdRouter, cmds,     &CmdNamesTI),
    TIFIELD(CmdRouter, hashes,   &u32sTI),
    TIFIELD(CmdRouter, default_, &CmdTI),
END_TYPE_INFO_FIELDS

TYPE_INFO_FIELDS(ArgDst)
    TIFIELD(ArgDst, varLoc, &InterfaceTI),
    TIFIELD(ArgDst, fmt,    &StrTI),
    TIFIELD(ArgDst, fmtCmd, &FmtCmdTI),
END_TYPE_INFO_FIELDS
TYPE_INFO_SLICE(ArgDst, ArgDsts);
TYPE_INFO_PTR(ArgDst);

TYPE_INFO_FIELDS(OptKV)
    TIFIELD(OptKV, name,   &StrTI),
    TIFIELD(OptKV, dst,    &ArgDstTI),
    TIFIELD(OptKV, isBool, &boolTI),
    TIFIELD(OptKV, append, &boolTI),
END_TYPE_INFO_FIELDS
TYPE_INFO_SLICE(OptKV, OptKVs);


TYPE_INFO_PROTO(OptMapperChain);
TYPE_INFO_PTR(OptMapperChain);

TYPE_INFO_FIELDS(OptMapperChain)
    TIFIELD(OptMapperChain, fake,     &ArgDstsTI),
    TIFIELD(OptMapperChain, head,     &ArgDstsTI),
    TIFIELD(OptMapperChain, optional, &ArgDstsTI),
    TIFIELD(OptMapperChain, elipsis,  &ArgDstPtrTI),

    TIFIELD(OptMapperChain, cmd,             &CmdTI),
    TIFIELD(OptMapperChain, onMoreArguments, &OptMapperChainPtrTI),
END_TYPE_INFO_FIELDS

TYPE_INFO_FIELDS(OptMapper)
    TIFIELD(OptMapper, frame,        &VMFrameInfoTI),
    TIFIELD(OptMapper, leaveElipsis, &boolTI),

    TIFIELD(OptMapper, shortOpts, &OptKVsTI),
    TIFIELD(OptMapper, longOpts,  &OptKVsTI),

    TIFIELD(OptMapper, chain, &OptMapperChainTI),
END_TYPE_INFO_FIELDS

TYPE_INFO_FIELDS(FrameMapper)
    TIFIELD(FrameMapper, frame, &VMFrameInfoTI),
    TIFIELD(FrameMapper, map,   &i32sTI),
    TIFIELD(FrameMapper, cmd,   &CmdTI),
END_TYPE_INFO_FIELDS
