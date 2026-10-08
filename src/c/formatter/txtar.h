// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

// TxTar is a text based archive format. Check
//     https://pkg.go.dev/golang.org/x/tools/txtar
// for its spec.
#pragma once

#include "core/str.h"

typedef struct TxTar TxTar;

// OpenTxTar mmaps the specified file and consumes the preamble. It doesn't
// process the whole file though, i.e. subsequent calls to TxTarGet actually
// look through the file.
TxTar *OpenTxTar(const char *filepath);

// TxTarFree releases the mmap. All Str'ings returned by TxTarPreamble and
// TxTarGet become invalid.
void TxTarFree(TxTar *t);

// TxTarPreamble returns txtar preamble, i.e. the openning part of before
// the first -- FILE -- header. This operation is cheap, since all the scanning
// was done in the openning phase.
Str TxTarPreamble(TxTar *t);

// TxTarGet lazily finds a specified file in the given archive.
Str TxTarGet(TxTar *t, Str name);

