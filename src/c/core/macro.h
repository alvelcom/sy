// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

#define IDENTITY(arg, a) a

#define COMMA(a, b)     a , b
#define PLUS(a, b)      a + b
#define SEMICOLON(a, b) a; b
#define ERR_SEQ(a, b)   ({ Error _err_seq = a; unlikely(_err_seq.tab) ? _err_seq : b; })
#define ERR_JOIN(a, b)  ({ Error _err_a = a; Error _err_b = b; ErrJoin(_err_a, _err_b); })

#define UNTIL_ERROR(...) REDUCE(IDENTITY, , NoError, ERR_SEQ,  __VA_ARGS__)
#define JOIN_ERRORS(...) REDUCE(IDENTITY, , NoError, ERR_JOIN, __VA_ARGS__)

#define REDUCE(macro, arg, zero, join, ...) REDUCE_EXPAND(macro, arg, zero, join, COUNT( __VA_ARGS__), __VA_ARGS__)
#define REDUCE_EXPAND(macro, arg, zero, join, count, ...) REDUCE_BUILD(macro, arg, zero, join, count, __VA_ARGS__)
#define REDUCE_BUILD( macro, arg, zero, join, count, ...) REDUCE_ ## count (macro, arg, zero, join, __VA_ARGS__)

#define APPLY(macro, ...) macro(__VA_ARGS__)

#define REDUCE_0( macro, arg, zero, join, ...)     zero
#define REDUCE_1( macro, arg, zero, join, it, ...) APPLY(macro, arg, it)
#define REDUCE_2( macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_1( macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_3( macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_2( macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_4( macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_3( macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_5( macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_4( macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_6( macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_5( macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_7( macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_6( macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_8( macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_7( macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_9( macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_8( macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_10(macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_9( macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_11(macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_10(macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_12(macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_11(macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_13(macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_12(macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_14(macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_13(macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_15(macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_14(macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_16(macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_15(macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_17(macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_16(macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_18(macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_17(macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_19(macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_18(macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_20(macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_19(macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_21(macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_20(macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_22(macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_21(macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_23(macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_22(macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_24(macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_23(macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_25(macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_24(macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_26(macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_25(macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_27(macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_26(macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_28(macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_27(macro, arg, zero, join, __VA_ARGS__))
#define REDUCE_29(macro, arg, zero, join, it, ...) join( APPLY(macro, arg, it), REDUCE_28(macro, arg, zero, join, __VA_ARGS__))

#define COUNT(...) COUNT_(__VA_ARGS__, 29, 28, 27, 26, 25, 24, 23, 22, 21, 20, 19, 18, 17, 16, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0)
#define COUNT_(_29, _28, _27, _26, _25, _24, _23, _22, _21, _20, _19, _18, _17, _16, _15, _14, _13, _12, _11, _10, _9, _8, _7, _6, _5, _4, _3, _2, _1, N, ...) N

// vim: nowrap
