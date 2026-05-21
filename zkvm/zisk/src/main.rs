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

#![no_main]
ziskos::entrypoint!(main);

// The C++ guest (zkvm/guest/ffi.cpp) owns input and output via the eth-act
// standard interface (zkvm/core/zkvm_io.h): it calls read_input to fetch the
// RLP-encoded witness and write_output to emit the 32-byte post-state root.
// ziskos supplies both symbols at link time, so Rust just dispatches.
extern "C" {
    fn monad_zkvm_execute_witness();
}

fn main() {
    unsafe { monad_zkvm_execute_witness() };
}
