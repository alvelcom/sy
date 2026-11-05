// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "richtext/doc.h"

#include "builtin/builtin.h"

/*
 * new
 */
extern OptMapper NewHashMapOpts;

static const CmdName newEntries[] = {
    { S("hashmap"), MkIface(OptMapperCmd, &NewHashMapOpts) },
};
static CmdRouter newRouter = MK_CMD_ROUTER("new", "create new values", newEntries, {});

/*
 * Top level builitin list
 */
IMPLEMENT_PROTO(Cmd, FalseCmd,  Empty);
IMPLEMENT_PROTO(Cmd, HashCmd,   Empty);
IMPLEMENT_PROTO(Cmd, HelpCmd,   Empty);
IMPLEMENT_PROTO(Cmd, LenCmd,    Empty);
IMPLEMENT_PROTO(Cmd, ListCmd,   Empty);
IMPLEMENT_PROTO(Cmd, LogCmd,    Empty);
IMPLEMENT_PROTO(Cmd, MinMaxCmd, bool);
IMPLEMENT_PROTO(Cmd, NowCmd,    Empty);
IMPLEMENT_PROTO(Cmd, NullCmd,   Empty);
IMPLEMENT_PROTO(Cmd, PanicCmd,  Empty);
IMPLEMENT_PROTO(Cmd, PrintCmd,  Empty);
IMPLEMENT_PROTO(Cmd, PutCmd,    Empty);
IMPLEMENT_PROTO(Cmd, ReturnCmd, Empty);
IMPLEMENT_PROTO(Cmd, SortCmd,   Empty);
IMPLEMENT_PROTO(Cmd, SystemCmd, Empty);
IMPLEMENT_PROTO(Cmd, TrueCmd,   Empty);

extern CmdRouter FromRouter, ToRouter;
extern CmdRouter JobsRouter, OSRouter, StrRouter, RuntimeRouter;

extern OptMapper BreakOpts;
extern OptMapper ConcatOpts;
extern OptMapper ContinueOpts;
extern OptMapper LenOpts;
extern OptMapper RangeOpts;
extern OptMapper SinceOpts;

static const bool constTrue = true, constFalse = false;

static const CmdName builtinEntries[] = {
    { S("break"),   MkIface(OptMapperCmd, &BreakOpts) },
    { S("concat"),  MkIface(OptMapperCmd, &ConcatOpts) },
    { S("continue"),MkIface(OptMapperCmd, &ContinueOpts) },
    { S("false"),   MkIface(FalseCmd,     EMPTY), .skip = true },
    { S("from"),    MkIface(CmdRouterCmd, &FromRouter) },
    { S("hash"),    MkIface(HashCmd,      EMPTY) },
    { S("help"),    MkIface(HelpCmd,      EMPTY), .skip = true },
    { S("jobs"),    MkIface(CmdRouterCmd, &JobsRouter) },
    { S("len"),     MkIface(LenCmd,       EMPTY) },
    { S("list"),    MkIface(ListCmd,      EMPTY) },
    { S("log"),     MkIface(LogCmd,       EMPTY) },
    { S("max"),     MkIfaceUnqual(MinMaxCmd, &constTrue) },
    { S("min"),     MkIfaceUnqual(MinMaxCmd, &constFalse) },
    { S("new"),     MkIface(CmdRouterCmd, &newRouter) },
    { S("now"),     MkIface(NowCmd,       EMPTY) },
    { S("null"),    MkIface(NullCmd,      EMPTY), .skip = true },
    { S("os"),      MkIface(CmdRouterCmd, &OSRouter) },
    { S("panic"),   MkIface(PanicCmd,     EMPTY) },
    { S("print"),   MkIface(PrintCmd,     EMPTY) },
    { S("put"),     MkIface(PutCmd,       EMPTY) },
    { S("range"),   MkIface(OptMapperCmd_Both, &RangeOpts) },
    { S("return"),  MkIface(ReturnCmd,    EMPTY) },
    { S("runtime"), MkIface(CmdRouterCmd, &RuntimeRouter) },
    { S("since"),   MkIface(OptMapperCmd, &SinceOpts) },
    { S("str"),     MkIface(CmdRouterCmd, &StrRouter) },
    { S("sort"),    MkIface(SortCmd,      EMPTY) },
    { S("system"),  MkIface(SystemCmd,    EMPTY) },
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

static void __attribute__(( constructor )) init() {
    CmdRouterRehashRecursively(&Builtins);
}
