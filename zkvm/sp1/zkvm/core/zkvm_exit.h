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

// SP1-backend zkvm_exit. Selected by guest/CMakeLists.txt adding
// zkvm/sp1/ BEFORE the shared include path, so <zkvm/core/zkvm_exit.h>
// resolves here for the SP1 cross-compile only. The actual halt is
// provided by sp1_zkvm::syscalls::syscall_halt at link time.

#ifndef ZKVM_EXIT_H
#define ZKVM_EXIT_H

[[noreturn]] void syscall_halt(unsigned char exit_code);

#ifdef __cplusplus
extern "C"
{
#endif

[[noreturn, gnu::always_inline]] inline void zkvm_exit(int status)
{
    syscall_halt(static_cast<unsigned char>(status));
}

#ifdef __cplusplus
}
#endif

#endif // ZKVM_EXIT_H
