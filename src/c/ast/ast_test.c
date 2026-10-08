// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include "ast/ast.h"
#include "testing/testing.h"

void testOpsOrder(OpDefs ops) {
    // parser assumes that operators are sorted in a special order: for
    // operators like + and ++, < and <=, i.e. the operators that have idential
    // first lexem, the two lexem operators should come first in the OpDef
    // array. This is effectively controlled by the enum order.

    if (ops.a[0].types[0] != LNull || ops.a[0].types[1] != LNull) {
        Fail("ops.a[0] should be {0}, but got something else");
        return;
    }

    for (i32 i = 1; i < ops.len; i++) {
        // find a single lexem operator
        if (ops.a[i].types[1] != LNull) {
            continue;
        }

        // ensure there is no other operators with the same first lexem
        // that come after it
        for (i32 j = i + 1; j < ops.len; j++) {
            if (ops.a[j].types[0] == ops.a[i].types[0] &&
                StrEqual(ops.a[j].texts[0], ops.a[i].texts[0])
            ) {
                Failf("Operator %+q (index %d) comes before %+q (index %d)",
                    ops.a[i].text, i,
                    ops.a[j].text, j);
            }
        }
    }
}

void TestExprOps() { testOpsOrder(ExprOps); }
void TestCmdOps()  { testOpsOrder(CmdOps);  }
