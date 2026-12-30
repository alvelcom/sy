// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "richtext/doc.h"

#include "builtin/builtin.h"

/*
 * new
 */
extern OptMapper NewOSPipeOpts, NewPipeOpts, NewHashMapOpts;

static const CmdName newEntries[] = {
    { S("hashmap"), MkIface(OptMapperCmd, &NewHashMapOpts) },
    { S("os-pipe"), MkIface(OptMapperCmd, &NewOSPipeOpts) },
    { S("pipe"),    MkIface(OptMapperCmd, &NewPipeOpts) },
};
static CmdRouter newRouter = MK_CMD_ROUTER("new", "create new values", newEntries, {});

/*
 * Top level builitin list
 */
IMPLEMENT_PROTO(Cmd, FalseCmd,  Empty);
IMPLEMENT_PROTO(Cmd, NullCmd,   Empty);
IMPLEMENT_PROTO(Cmd, ReturnCmd, Empty);
IMPLEMENT_PROTO(Cmd, TrueCmd,   Empty);

extern CmdRouter FromRouter, ToRouter;
extern CmdRouter JobsRouter, OSRouter, StrRouter, RuntimeRouter;

extern OptMapper BreakOpts;
extern OptMapper CloseOpts, ConcatOpts, ContinueOpts;
extern OptMapper GetOpts, GlobOpts;
extern OptMapper HashOpts;
extern OptMapper LenOpts, LogOpts, ListOpts;
extern OptMapper MaxOpts, MinOpts;
extern OptMapper NowOpts;
extern OptMapper PanicOpts, PrintOpts, PutOpts;
extern OptMapper RangeOpts;
extern OptMapper SinceOpts, SortOpts, SystemOpts;

static const CmdName builtinEntries[] = {
    { S("break"),   MkIface(OptMapperCmd, &BreakOpts), .skip = true },
    { S("close"),   MkIface(OptMapperCmd, &CloseOpts), },
    { S("concat"),  MkIface(OptMapperCmd, &ConcatOpts) },
    { S("continue"),MkIface(OptMapperCmd, &ContinueOpts), .skip = true },
    { S("false"),   MkIface(FalseCmd,     EMPTY), .skip = true },
    { S("from"),    MkIface(CmdRouterCmd, &FromRouter) },
    { S("get"),     MkIface(OptMapperCmd, &GetOpts) },
    { S("glob"),    MkIface(OptMapperCmd, &GlobOpts) },
    { S("hash"),    MkIface(OptMapperCmd, &HashOpts) },
    { S("jobs"),    MkIface(CmdRouterCmd, &JobsRouter) },
    { S("len"),     MkIface(OptMapperCmd, &LenOpts) },
    { S("list"),    MkIface(OptMapperCmd, &ListOpts) },
    { S("log"),     MkIface(OptMapperCmd, &LogOpts) },
    { S("max"),     MkIface(OptMapperCmd, &MaxOpts) },
    { S("min"),     MkIface(OptMapperCmd, &MinOpts) },
    { S("new"),     MkIface(CmdRouterCmd, &newRouter) },
    { S("now"),     MkIface(OptMapperCmd, &NowOpts) },
    { S("null"),    MkIface(NullCmd,      EMPTY), .skip = true },
    { S("os"),      MkIface(CmdRouterCmd, &OSRouter) },
    { S("panic"),   MkIface(OptMapperCmd, &PanicOpts) },
    { S("print"),   MkIface(OptMapperCmd, &PrintOpts) },
    { S("put"),     MkIface(OptMapperCmd, &PutOpts) },
    { S("range"),   MkIface(OptMapperCmd_Both, &RangeOpts) },
    { S("return"),  MkIface(ReturnCmd,    EMPTY), .skip = true },
    { S("runtime"), MkIface(CmdRouterCmd, &RuntimeRouter) },
    { S("since"),   MkIface(OptMapperCmd, &SinceOpts) },
    { S("str"),     MkIface(CmdRouterCmd, &StrRouter) },
    { S("sort"),    MkIface(OptMapperCmd, &SortOpts) },
    { S("system"),  MkIface(OptMapperCmd, &SystemOpts) },
    { S("to"),      MkIface(CmdRouterCmd, &ToRouter) },
    { S("true"),    MkIface(TrueCmd,      EMPTY), .skip = true },
};

static Error descBuiltins(void *, RichBlock b) {
    return RichPrintln(
        b,
        "Use ", BOLD, "help ", ITALIC, "command", " to get further info, "
        "for example ", BOLD, "help jobs run\n\n",

        "For more information about the language, its syntax and concepts, visit ",
        UNDERLINE, NO_BREAK, "https://syshell.org/"
    );
}

CmdRouter Builtins = {
    .name = S("sy"),
    .summary = S("built-in functions"),
    .prologue = MkFuncEx(Doc, descBuiltins, Empty, NULL),
    .builtin = true,
    .dontPrefix = true,
    .cmds = {
        (CmdName *)builtinEntries,
        ARRAY_LEN(builtinEntries),
    },
    .hashes = ((u32s){
        (u32[ ARRAY_LEN(builtinEntries) ]){},
        ARRAY_LEN(builtinEntries)
    }),
};

void BuiltinsInit() {
    CmdRouterRehashRecursively(&Builtins);
}
