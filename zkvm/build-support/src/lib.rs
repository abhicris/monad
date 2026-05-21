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

//! Shared cmake-driver logic for the ZisK and SP1 guest build.rs files.
//!
//! Both crates drive `zkvm/guest/CMakeLists.txt` directly as the top-level
//! CMake project. The only backend-distinguishing cmake input is
//! `MONAD_ZKVM_GUEST_TARGET` (`zisk` or `sp1`) — the cmake derives the target
//! name (`monad-zkvm-guest-<suffix>`) and the per-backend mirror include
//! directory (`zkvm/<suffix>/`) from that. Backends also differ in RISC-V
//! march/flags and a couple of linker args, handled here. Consumer build.rs
//! files just call `Backend::Zisk.build_guest_lib()` (or `Sp1`).

use std::{env, path::PathBuf, process::Command};

// SP1 v6's RISC-V profile is rv64im (no atomics); ZisK's is rv64ima. The
// default zkvm/ toolchain file picks rv64ima, so for SP1 we override the
// CMAKE_*_FLAGS_INIT block.
const SP1_C_FLAGS: &str = "-march=rv64im -mabi=lp64 -mcmodel=medany \
    -nostartfiles -ffunction-sections -fdata-sections";
const SP1_CXX_FLAGS: &str = "-march=rv64im -mabi=lp64 -mcmodel=medany \
    -nostartfiles -nostdlib++ -fno-exceptions -fno-rtti \
    -ffunction-sections -fdata-sections";
const SP1_ASM_FLAGS: &str = "-march=rv64im -mabi=lp64";

#[derive(Clone, Copy, Debug)]
pub enum Backend {
    Zisk,
    Sp1,
}

impl Backend {
    /// Short suffix used as the cmake `MONAD_ZKVM_GUEST_TARGET` value and
    /// as the per-backend mirror-directory name under `zkvm/`.
    fn name(self) -> &'static str {
        match self {
            Self::Zisk => "zisk",
            Self::Sp1 => "sp1",
        }
    }

    /// Fully-qualified cmake target name produced by
    /// `zkvm/guest/CMakeLists.txt` for this backend.
    fn guest_target(self) -> String {
        format!("monad-zkvm-guest-{}", self.name())
    }

    /// Drive the zkvm/ CMake project to build `libmonad-zkvm-guest-<backend>.a`
    /// for this backend, then emit the `cargo:rustc-link-*` directives needed
    /// to link it into the consuming crate.
    ///
    /// Always cross-compiles to RISC-V. Host x86 iteration goes through the
    /// `monad-zkvm-x86-test-runner` executable produced by the main host
    /// CMake build, not through cargo.
    ///
    /// Caller's `CARGO_MANIFEST_DIR` is used to locate the repo root and
    /// the optional `align.ld` linker script (ZisK only).
    pub fn build_guest_lib(self) {
        let manifest = manifest_dir();
        let repo_root = locate_repo_root(&manifest);
        let zkvm_dir = repo_root.join("zkvm");
        let guest_dir = zkvm_dir.join("guest");
        let toolchain =
            repo_root.join("category/core/toolchains/riscv64-elf-toolchain.cmake");

        emit_rerun_directives(&zkvm_dir, &repo_root);

        let target = env::var("TARGET").expect("cargo TARGET unset");
        let guest_target = self.guest_target();

        let mut cfg = cmake::Config::new(&guest_dir);
        cfg.define("MONAD_ZKVM_GUEST_TARGET", self.name())
            .define("CMAKE_TOOLCHAIN_FILE", &toolchain)
            .profile("Release")
            .build_target(&guest_target);
        if let Some(dir) = riscv_toolchain_dir(&target) {
            cfg.define("RISCV_TOOLCHAIN_DIR", &dir);
        }

        // cmake-rs forces CMAKE_PREFIX_PATH="" (env) to keep host-build paths
        // from leaking in; we still need find_package(Boost CONFIG) to locate
        // the host BoostConfig.cmake (Boost.Outcome is the only header-only
        // Boost piece we use). Pass it as a cmake variable instead, which
        // takes precedence over the env wipe.
        let prefix_path = env::var("CMAKE_PREFIX_PATH").unwrap_or_else(|_| {
            "/usr".to_string()
        });
        cfg.define("CMAKE_PREFIX_PATH", &prefix_path);

        match self {
            Self::Zisk => {
                let align_ld = manifest.join("align.ld");
                println!("cargo:rustc-link-arg=-T{}", align_ld.display());
                println!("cargo:rustc-link-arg=--gc-sections");
            }
            Self::Sp1 => {
                cfg.define("CMAKE_C_FLAGS_INIT", SP1_C_FLAGS)
                    .define("CMAKE_CXX_FLAGS_INIT", SP1_CXX_FLAGS)
                    .define("CMAKE_ASM_FLAGS_INIT", SP1_ASM_FLAGS);
                println!("cargo:rustc-link-arg=--gc-sections");
            }
        }

        let dst = cfg.build();
        // guest/ is now the cmake project root, so the static archive ends
        // up directly in <dst>/build/, not in a guest/ subdir.
        println!(
            "cargo:rustc-link-search=native={}",
            dst.join("build").display()
        );
        println!("cargo:rustc-link-lib=static={guest_target}");
    }
}

fn manifest_dir() -> PathBuf {
    PathBuf::from(env::var("CARGO_MANIFEST_DIR").expect("CARGO_MANIFEST_DIR unset"))
}

// Walk upward from the caller's manifest until we find
// `zkvm/guest/CMakeLists.txt`, which marks the monad repo root. Works for
// both zkvm/zisk and zkvm/sp1/program callers.
fn locate_repo_root(manifest: &PathBuf) -> PathBuf {
    let mut p = manifest.as_path();
    loop {
        if p.join("zkvm/guest/CMakeLists.txt").exists() {
            return p.to_path_buf();
        }
        p = p
            .parent()
            .expect("failed to locate monad repo root from build.rs CARGO_MANIFEST_DIR");
    }
}

fn emit_rerun_directives(zkvm_dir: &PathBuf, repo_root: &PathBuf) {
    println!("cargo:rerun-if-changed=build.rs");
    for sub in ["guest", "core", "category"] {
        println!("cargo:rerun-if-changed={}", zkvm_dir.join(sub).display());
    }
    println!(
        "cargo:rerun-if-changed={}",
        repo_root.join("category").display()
    );
    println!(
        "cargo:rerun-if-changed={}",
        repo_root.join("cmake").display()
    );
}

// Derive RISCV_TOOLCHAIN_DIR from CC_<target> (set by .cargo/config.toml or
// the cargo env). The toolchain file expects <dir>/bin/<prefix>-gcc, so we
// walk up two parents from the compiler path.
fn riscv_toolchain_dir(target: &str) -> Option<String> {
    let key = format!("CC_{}", target.replace('-', "_"));
    let cc = env::var(&key).ok().or_else(|| env::var("CC").ok())?;
    let path = PathBuf::from(cc);
    let bin = path.parent()?;
    if bin.file_name()? != "bin" {
        return None;
    }
    Some(bin.parent()?.to_string_lossy().into_owned())
}

// Path to the cross-compiler binary (e.g. riscv64-unknown-elf-gcc) for the
// active TARGET. Resolved the same way cmake-rs would: CC_<sanitized-target>
// env var (set by .cargo/config.toml) falling back to plain CC.
fn cross_compiler() -> Option<PathBuf> {
    let target = env::var("TARGET").ok()?;
    let key = format!("CC_{}", target.replace('-', "_"));
    let cc = env::var(&key).ok().or_else(|| env::var("CC").ok())?;
    Some(PathBuf::from(cc))
}

// Resolve a toolchain-shipped archive to its absolute path via
// `<cc> -print-file-name=<archive>`. GCC returns the input unchanged if it
// can't find the file; we treat that as "not found" so callers can skip the
// link directive instead of feeding the linker a relative filename.
fn print_file_name(cc: &PathBuf, archive: &str) -> Option<String> {
    let output = Command::new(cc)
        .arg(format!("-print-file-name={}", archive))
        .output()
        .ok()?;
    if !output.status.success() {
        return None;
    }
    let path = String::from_utf8(output.stdout).ok()?.trim().to_string();
    if path == archive || path.is_empty() {
        return None; // Compiler couldn't locate it.
    }
    Some(path)
}
