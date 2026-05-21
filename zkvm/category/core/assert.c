// Copyright (C) 2025-26 Category Labs, Inc.
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.

// zkVM replacement for category/core/assert.c. The host implementation
// reaches for POSIX (`write`, `STDERR_FILENO`), glibc-isms (`strlcpy`,
// `__progname`), and a separate stack-backtrace TU — none of which the
// bare-metal cross-compile can supply. In the zkVM we just halt via
// `zkvm_exit(1)`, which the prover surfaces as a failing run. Diagnostics
// (the expression, file, line, message) are dropped — they aren't useful
// inside a proof anyway.

#include <category/core/assert.h>

#include <zkvm/core/zkvm_exit.h>

void monad_assertion_failed(
    char const *const expr, char const *const function, char const *const file,
    long const line, char const *const msg)
{
    (void)expr;
    (void)function;
    (void)file;
    (void)line;
    (void)msg;
    zkvm_exit(1);
}
