// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#include "unilex/lexer.h"

#include "ast/ast_gen.h"

enum ExprOperator : i32 {
    ONull = 0,

    /* math */
    OPower,
    OConcat,
    OAdd,
    OSub,
    OMul,
    OIDiv,
    ODiv,
    OMod,

    /* recover */
    ORecover,

    /* compare */
    OLtE,
    OGtE,
    OCmp,
    OLt,
    OGt,
    OEq,
    ONEq,
    ONIn,
    OIn,

    /* logic */
    OAnd,
    OOr,
};

enum UnaryOperator : i32 {
    // ONull,
    ONot = 1,
    OMinus,
    OPlus,
};

#define MAX_EXPR_OPERATOR OOr
#define MAX_UNARY_OPERATOR OPlus

enum CmdOperator : i32 {
    CONull = 0,
    COOr,
    COAnd,
    COPipe,
};

typedef struct {
    Str text;

    // lexem definition
    enum Lex types[2];
    Str      texts[2];

    i32 precedence;
} OpDef;
DEFINE_SLICE(OpDef,    OpDefs);

DEFINE_SLICE(Node,     Nodes);
DEFINE_SLICE(NodeExpr, NodeExprs);
DEFINE_SLICE(NodeStmt, NodeStmts);

DEFINE_SLICE(NodeSelector, NodeSelectors);

TYPE_INFO_PROTO(Node);
TYPE_INFO_PROTO(Nodes);

typedef struct CommentGroup {
    SourceRange range;
    Strs text;
} CommentGroup;
TYPE_INFO_PROTO(CommentGroup);
DEFINE_SLICE(CommentGroup, CommentGroups);
TYPE_INFO_PROTO(CommentGroups);

// NodeBase contains common fields for all nodes
typedef struct NodeBase {
    SourceRange range;

    // interim solution to store information for the semantic pass and
    // interpretation
    Interface semantic;
    Interface interp;
} NodeBase;

// `_` in `$a, _, $b := command`
typedef struct NodeUnderscore {
    NodeBase base;

    Lexem underscore;
} NodeUnderscore;

// `$varName`
typedef struct NodeVar {
    NodeBase base;

    Lexem dollar;
    Str name;
} NodeVar;

// `$`
typedef struct NodePath {
    NodeBase base;

    Lexem dollar;
} NodePath;

typedef struct NodeBool {
    NodeBase base;
    bool value;
} NodeBool;

typedef struct NodeNil {
    NodeBase base;
} NodeNil;

typedef struct NodeNum {
    NodeBase base;

    i64 whole;
    f64 frac;
    Str src;
    bool fp;

    bool mustMatchFormat;
} NodeNum;

// `curl` in `curl http://...`
typedef struct NodeStr {
    NodeBase base;

    Str str;
    bool escaped;
} NodeStr;

typedef struct NodeQuotedStr {
    NodeBase base;

    Lexem left, right;
    NodeExprs parts;
} NodeQuotedStr;

// `.fieldName` in `$var.fieldName`
typedef struct NodeField {
    NodeBase base;

    Lexem dot;
    Str name;
} NodeField;

// `[index]` in `$var[index]`
typedef struct NodeIndex {
    NodeBase base;

    NodeExpr index;
    Lexem left, right; // brackets
} NodeIndex;

// `[begin..end]` in `$var[begin..end]`
typedef struct NodeSlice {
    NodeBase base;

    NodeExpr begin;
    NodeExpr end;
    Lexem left, right; // brackets
} NodeSlice;                       

// `[]` in `$var[] = 10`
typedef struct NodeAppend {
    NodeBase base;

    Lexem left, right;
} NodeAppend;

// `:fmt` in `$var:fmt`
typedef struct NodeColon {
    NodeBase base;

    Lexem colon;
    Str fmt;
} NodeColon;

// `@fmt` in `$var@fmt`
typedef struct NodeAt {
    NodeBase base;

    Lexem at;
    Str fmt;
} NodeAt;

// `.$path` in `$var.$path`
typedef struct NodePathSel {
    NodeBase base;

    Lexem dot;
    NodeVar path;
} NodePathSel;

// `?(expr)` in `$var?(expr)`
typedef struct NodeFallback {
    NodeBase base;

    Lexem mark;
    NodeExpr expr;
} NodeFallback;

// NodeSel is a container for several selectors
typedef struct NodeSel {
    NodeBase base;

    NodeExpr      expr;
    NodeSelectors sels;

    bool path;
} NodeSel;

// `(json)$abc` in `(json)$abc = "[1,2,3]"`
//   ^    ^--- body
//   ^--- fmt
// used only in declarations.
typedef struct NodeConvert {
    NodeBase base;

    Lexem left, right;
    Str fmt;
    NodeExpr body;
} NodeConvert;

typedef struct NodeInlineExpr {
    NodeBase base;

    Lexem left, right;
    NodeExpr expr;
} NodeInlineExpr;

typedef struct NodeInlineCmd {
    NodeBase base;

    Lexem left, right;
    NodeCmd cmd;
} NodeInlineCmd;

typedef struct NodeListEntry {
    NodeBase base;

    NodeExpr value;
    Lexem comma;
} NodeListEntry;
DEFINE_SLICE(NodeListEntry, NodeListEntries);

typedef struct NodeList {
    NodeBase base;

    Lexem left, right;
    NodeListEntries entries;
} NodeList;

typedef struct NodeListCmd {
    NodeBase base;

    Lexem left, right;
    NodeCmd cmd;
} NodeListCmd;

typedef struct NodeMapEntry {
    NodeBase base;

    Lexem colon, comma;
    NodeExpr key, value;
} NodeMapEntry;
DEFINE_SLICE(NodeMapEntry, NodeMapEntries);

typedef struct NodeMap {
    NodeBase base;

    Lexem left, right;
    NodeMapEntries entries;
} NodeMap;

typedef struct NodeUnary {
    NodeBase base;

    NodeExpr expr;
    enum UnaryOperator op;
} NodeUnary;

// two expressions joined with a +, *, 'and', 'or', or any other binary operator
typedef struct NodeBinary {
    NodeBase base;

    NodeExpr left, right;
    Lexem opLexems[2];
    enum ExprOperator op;
} NodeBinary;

// `{ stmt; smts; ...}`
typedef struct NodeBlock {
    NodeBase base;

    NodeStmts stmts;

    Lexem left, right; // brackets
} NodeBlock;

// `-> stmt`
// `-> expr`
typedef struct NodeArrow {
    NodeBase base;

    NodeCmd  cmd;
    NodeExpr expr;
} NodeArrow;

// `--name $var`
// `--name|--altname $var`
typedef struct NodeOpt {
    NodeBase base;

    Strs keys;
    NodeExpr var;

    CommentGroup *doc;
} NodeOpt;
DEFINE_SLICE(NodeOpt *, NodeOpts);
#define NodeOptToNode(o) ((Node){ .type = NOpt, .opt = o })

typedef struct NodeArg {
    NodeBase base;

    Lexem prefix[3];
    bool optional;
    NodeExpr var;

    CommentGroup *doc;
} NodeArg;
DEFINE_SLICE(NodeArg *,  NodeArgs);
#define NodeArgToNode(a) ((Node){ .type = NArg, .arg = a })

// `arg arg ... delim`
// delim is optional
typedef struct NodeArgGroup {
    NodeBase base;

    NodeArgs args;

    Lexem delim[2];
} NodeArgGroup;
DEFINE_SLICE(NodeArgGroup *,  NodeArgGroups);

// `fn name+ opts arggroup* { body }`
// `fn name* opts arggroup* { body }`
// optionally without a name, when used as an expression
typedef struct NodeFunc {
    NodeBase base;

    CommentGroup *doc;

    SourceRange header;
    Strs names;

    NodeOpts      opts;
    NodeArgGroups groups;


    NodeCmd body;
} NodeFunc;

// two commands joined with |, &&, or ||
typedef struct NodeBinCmd {
    NodeBase base;

    NodeCmd left, right;
    Lexem opLexems[2];
    enum CmdOperator op;
} NodeBinCmd;

// word is several expressions concatenated together, e.g. in
// `ssh user@$host` there are two words, `ssh` and `user@$host`;
// the latter consists of 3 expressions:
//    `user`  (NodeStr)
//    `@`     (NodeStr)
//    `$host` (NodeVar)
typedef struct NodeWord {
    NodeBase base;

    NodeExprs exprs;
} NodeWord;

DEFINE_SLICE(NodeWord, NodeWords);

typedef struct NodeExec {
    NodeBase base;

    NodeExprs words;
} NodeExec;

typedef struct NodeWhile {
    NodeBase base;

    NodeExpr cond;
    NodeCmd  body;
} NodeWhile;

// `for` is very versatile and has it's own mini language
//
//     <for>   = for [<decl>] [in <expr>] <chain>
//     <chain> = ø
//             | if <expr> <chain>
//             | { <block> }
//             | <command>
//
typedef struct NodeFor {
    NodeBase base;

    NodeExpr vars[2];
    NodeExpr iterator;
    NodeCmd  chain;
} NodeFor;
typedef struct NodeForIf {
    NodeBase base;
    NodeExpr cond;
    NodeCmd  chain;
} NodeForIf;

// `if <expr> { <block> }`
// `if <expr> { <block> } else { <block> }`
typedef struct NodeIf {
    NodeBase base;

    Lexem if_, else_;
    NodeExpr cond;

    NodeCmd then;
    NodeCmd otherwise;
} NodeIf;

// `cmd > file`
typedef struct NodeRedirect {
    NodeBase base;

    NodeCmd cmd;

    enum {
        NRTo,
        NRAppend,
        NRFrom,
    } direction;
    Lexem arrow;

    NodeExpr file;
} NodeRedirect;

typedef struct NodeForward {
    NodeBase base;
    Lexem arrow[2];
    NodeCmd cmd;
} NodeForward;

typedef struct NodeCmdStmt {
    NodeBase base;

    NodeCmd cmd;
} NodeCmdStmt;

typedef struct NodeAssign {
    NodeBase base;

    NodeExprs left;
    Lexems leftCommas;

    enum ExprOperator op;
    Lexem signs[3];
    bool isDeclare;

    NodeExprs right;
    Lexems rightCommas;
    // xor -- only one should be set -- right or rightCmd
    NodeCmd rightCmd;
} NodeAssign;

typedef struct NodeExpand {
    NodeBase base;

    NodeExpr expr;
    Lexem elipsis[3];
} NodeExpand;

typedef struct NodeImport {
    NodeBase base;

    Lexem import;
    Str name;
} NodeImport;

typedef struct NodeFile {
    NodeBase base;

    CommentGroup *doc;

    NodeStmts stmts;
} NodeFile;

extern const Str NodeNames[];

extern const OpDefs ExprOps;
extern const OpDefs UnaryOps;
extern const OpDefs AssignOps;
extern const OpDefs CmdOps;

// NodeWalk calls visiter for the given node n and later for all its children
// in the BFS order. If visiter returns true, it stops the processing of this
// subtree. NodeWalk returns how many nodes it has processed;
i32 NodeWalk(
    Node n,
    bool visiter(void *arg, Node n), void *arg
);

i32 NodeWalkEx(Node n, bool visiter(void *arg, Node n, Nodes stack), void *arg);
i32 NodeWalkContinue(
    Node n, Nodes stack,
    bool visiter(void *arg, Node n, Nodes stack), void *arg
);

Nodes NodeFindByPos(Arena *a, Node n, SourcePos pos);

Str NodeExprAsStr(Arena *a, NodeExpr n);
Strs NodeExprsAsStrs(Arena *a, NodeExprs exprs);
