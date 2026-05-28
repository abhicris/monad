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

// zkVM shadow of category/core/assert.h. Two divergences from the host:
//
//   1. `monad_assertion_failed` becomes a macro expanding to zkvm_exit(1),
//      so no TU emits a call to the function. That kills the link-time
//      dependency on a separate assert.c body — the bare-metal halt is
//      generated inline at every assertion call site.
//
//   2. `MONAD_ASSERT_PRINTF` / `MONAD_ABORT_PRINTF` skip the snprintf
//      machinery — the diagnostic was always discarded by the zkVM's
//      assertion landing pad, and the format args typically pulled in
//      fmt::join via fmt::format("{}", bytes32_t).c_str(), which doesn't
//      exist when `fmt` aliases to std::.

#pragma once

#include_next <category/core/assert.h>

#include <zkvm/core/zkvm_exit.h>

#define monad_assertion_failed(expr, function, file, line, msg) zkvm_exit(1)

#undef MONAD_ASSERT_PRINTF
#undef MONAD_ABORT_PRINTF

#define MONAD_ASSERT_PRINTF(expr, format, ...)                                 \
    if (MONAD_LIKELY(expr)) { /* likeliest */                                  \
    }                                                                          \
    else {                                                                     \
        zkvm_exit(1);                                                          \
    }

#define MONAD_ABORT_PRINTF(format, ...) zkvm_exit(1)
