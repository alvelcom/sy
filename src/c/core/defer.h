// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#pragma once

// defer executes a following block after once the scope is left. It is
// different from the defer in golang that is executed once function is left.
//
// int main() {
//     FILE *f = fopen(...);
//     defer { fclose(f); }
//     ...
// }
//
// PUSH is used to temporarily overwrite a value till the end of a scope. It
// stacks nicely with defers.
//
// void redirect(VM *vm) {
//     FILE *f = fopen(...);
//     PUSH(Source, vm->in) = MkIface(FILESource, f);
//     PUSH(ARC *, vm->inArc) = NewARC(MkIface(FILECloser, f));
//     defer { ARCFree(vm->inArc) }
//
//     ...
// }
//

#if __has_include(<stddefer.h>)
#   include <stddefer.h>
#elif defined(__GNUC__)

#	define defer defer__(__COUNTER__)
#	define defer__(x) defer_(x)
#	define defer_(x)                                                \
		auto void defer_##x (int *);                                \
		int __attribute__((cleanup (defer_##x))) _defer_var_##x;    \
		void defer_##x (int *)

#else
#	error Unknown compiler
#endif

#define PUSH(ty, lvalue) PUSH__(ty, lvalue, __COUNTER__)
#define PUSH__(ty, lvalue, x) PUSH_(ty, lvalue, x)
#define PUSH_(ty, lvalue, x)            \
    ty _pushed_##x = (lvalue);          \
    defer { (lvalue) = _pushed_##x; }   \
    (lvalue)
