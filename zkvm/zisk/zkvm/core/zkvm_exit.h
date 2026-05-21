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

// ZisK-backend zkvm_exit. Selected by guest/CMakeLists.txt adding
// zkvm/zisk/ BEFORE the shared include path, so <zkvm/core/zkvm_exit.h>
// resolves here for the ZisK cross-compile only.

#ifndef ZKVM_EXIT_H
#define ZKVM_EXIT_H

#ifdef __cplusplus
extern "C"
{
#endif

[[noreturn]] inline void zkvm_exit(int status)
{
    register int a0 __asm__("a0") = status;
    register int a7 __asm__("a7") = 93;
    __asm__ volatile("ecall" : : "r"(a0), "r"(a7));
    __builtin_unreachable();
}

#ifdef __cplusplus
}
#endif

#endif // ZKVM_EXIT_H
