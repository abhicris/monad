# Copyright (C) 2025-26 Category Labs, Inc.
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <http://www.gnu.org/licenses/>.

# Helpers used by zkvm/CMakeLists.txt. Expects MONAD_ROOT to be set by the
# caller before invoking the functions below that use it.

# Apply RISC-V cross-compile compile options (warning suppressions, mirror
# include paths, bare-metal preprocessor definitions) to a target that has
# already had monad_compile_options applied. Only called in cross-compile
# mode — the x86 host build of monad-zkvm-guest-x86 doesn't need this.
#
# Requires MONAD_ZKVM_BACKEND_INCLUDE_DIR to be set by the caller to the
# path of the per-backend mirror tree (zkvm/zisk/ or zkvm/sp1/). That mirror
# supplies the right zkvm/core/zkvm_exit.h via BEFORE-include shadowing,
# replacing the old MONAD_ZKVM_${BACKEND} preprocessor branch.
function(monad_riscv_compile_options target)
    if(NOT DEFINED MONAD_ZKVM_BACKEND_INCLUDE_DIR)
        message(FATAL_ERROR
            "monad_riscv_compile_options(${target}): "
            "MONAD_ZKVM_BACKEND_INCLUDE_DIR must be set "
            "(path to zkvm/zisk/ or zkvm/sp1/)")
    endif()

    # GCC 15+ checks uninstantiated template bodies for errors
    # (-Wtemplate-body). This fires on constexpr-guarded AVX2 code paths
    # that are never instantiated on non-x86 targets.
    # Gated on COMPILE_LANGUAGE:CXX — the flag is C++-only; applying it to
    # C TUs (e.g. assert.c) makes GCC emit a `command-line option ... is
    # valid for C++/ObjC++ but not for C` error under -Werror.
    target_compile_options(
        ${target} PRIVATE
        $<$<COMPILE_LANG_AND_ID:CXX,GNU>:-Wno-template-body>)

    # Per-backend mirror (zkvm/zisk/ or zkvm/sp1/) takes priority over the
    # shared shadow tree (zkvm/) for files that exist in both — notably
    # zkvm/core/zkvm_exit.h, which lives only in the per-backend dirs.
    target_include_directories(${target}
        BEFORE PUBLIC "${ZKVM_INCLUDE_DIR}")
    target_include_directories(${target}
        BEFORE PUBLIC "${MONAD_ZKVM_BACKEND_INCLUDE_DIR}")
    target_include_directories(${target} PUBLIC "${MONAD_ROOT}")

    # NDEBUG: bare-metal zkVM has no libc, so __assert_func is missing.
    # _GLIBCXX_HAVE_ALIGNED_ALLOC: tells libstdc++ that our libc shim
    # (zkvm/core/libc.cpp) provides aligned_alloc; without it,
    # <cstdlib> does not expose std::aligned_alloc under newlib.
    target_compile_definitions(${target} PUBLIC
        NDEBUG _GLIBCXX_HAVE_ALIGNED_ALLOC)
endfunction()

# Remove entries from a target's SOURCES whose path ends with one of the
# given patterns. Used to strip host-only files (e.g. x86 assembly) from
# targets that are otherwise shared with the host build.
function(monad_zkvm_drop_sources target)
    get_target_property(_srcs ${target} SOURCES)
    set(_kept "")
    foreach(s ${_srcs})
        set(_drop OFF)
        foreach(pat ${ARGN})
            if(s MATCHES "(^|/)${pat}$")
                set(_drop ON)
                break()
            endif()
        endforeach()
        if(NOT _drop)
            list(APPEND _kept "${s}")
        endif()
    endforeach()
    set_property(TARGET ${target} PROPERTY SOURCES ${_kept})
endfunction()

# Remove the named libraries from a target's LINK_LIBRARIES.
function(monad_zkvm_drop_link_libraries target)
    get_target_property(_libs ${target} LINK_LIBRARIES)
    foreach(lib ${ARGN})
        list(REMOVE_ITEM _libs "${lib}")
    endforeach()
    set_property(TARGET ${target} PROPERTY LINK_LIBRARIES ${_libs})
endfunction()

# Replace each named host source with its zkVM mirror counterpart.
# Each argument is a repo-root-relative path; the mirror must exist at
# ${MONAD_ROOT}/zkvm/${path}.
function(monad_zkvm_shadow_sources target)
    foreach(rel ${ARGN})
        if(NOT EXISTS "${MONAD_ROOT}/zkvm/${rel}")
            message(FATAL_ERROR
                "monad_zkvm_shadow_sources: missing mirror ${MONAD_ROOT}/zkvm/${rel}")
        endif()
    endforeach()
    get_target_property(_srcs ${target} SOURCES)
    set(_kept "")
    foreach(s ${_srcs})
        set(_shadow OFF)
        foreach(rel ${ARGN})
            if(s MATCHES "(^|/)${rel}$")
                set(_shadow ON)
                break()
            endif()
        endforeach()
        if(NOT _shadow)
            list(APPEND _kept "${s}")
        endif()
    endforeach()
    set_property(TARGET ${target} PROPERTY SOURCES ${_kept})
    foreach(rel ${ARGN})
        target_sources(${target} PRIVATE "${MONAD_ROOT}/zkvm/${rel}")
    endforeach()
endfunction()
