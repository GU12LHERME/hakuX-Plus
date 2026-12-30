#!/usr/bin/env bash
# hakuX Plus: the console sound's JIT (native/dev/apu/dsp/dsp_jit.c): Matt
# Borgerson's dsp56300 (MIT, Rust and Cranelift, what xemu uses) as static
# libraries for the phone and for this computer (the host tests).
#
#   ANDROID_NDK=... tools/native/dsp56300.sh <dir>
#
# leaves <dir>/include/dsp56300.h, <dir>/android/ and <dir>/host/libdsp56300_emu_ffi.a
set -euo pipefail
rev=f1b9fcdbd10049aba38ad3a952d2eb2628acfe98
mkdir -p "$1"
cd "$1"
[ "$(cat .built 2> /dev/null)" = "$rev $ANDROID_NDK" ] && exit 0
rm -rf src .built
git init -q src
git -C src fetch -q --depth 1 https://github.com/mborgerson/dsp56300 "$rev"
git -C src checkout -q FETCH_HEAD
bin="$ANDROID_NDK/toolchains/llvm/prebuilt/linux-x86_64/bin"
export CC_aarch64_linux_android="$bin/aarch64-linux-android28-clang" AR_aarch64_linux_android="$bin/llvm-ar"
export CARGO_TARGET_AARCH64_LINUX_ANDROID_LINKER="$CC_aarch64_linux_android"
# the toolchain the crate names (its rust-toolchain.toml), which has what it needs; small, one unit
export CARGO_PROFILE_RELEASE_PANIC=abort CARGO_PROFILE_RELEASE_LTO=fat CARGO_PROFILE_RELEASE_CODEGEN_UNITS=1
cd src
rustup target add aarch64-linux-android x86_64-unknown-linux-gnu
for t in aarch64-linux-android x86_64-unknown-linux-gnu; do
  cargo build -q --release --locked -p dsp56300-emu-ffi --target "$t"
done
cd ..
mkdir -p include android host
cp src/crates/emu-ffi/include/dsp56300.h include/
cp src/target/aarch64-linux-android/release/libdsp56300_emu_ffi.a android/
cp src/target/x86_64-unknown-linux-gnu/release/libdsp56300_emu_ffi.a host/
ls -la android host
rm -rf src
echo "$rev $ANDROID_NDK" > .built
