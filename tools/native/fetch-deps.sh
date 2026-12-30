#!/usr/bin/env bash
# The core's third-party sources at the revisions android/README.md lists,
# into a directory for CMake's NC_DEPS.
#
#   tools/native/fetch-deps.sh <dir>
set -euo pipefail
here=$(cd "$(dirname "$0")/../.." && pwd)
mkdir -p "$1"
cd "$1"

# get <dir> <url> <ref, a tag or a full commit> [<mirror url>]
get() {
  [ -f "$1/.fetched" ] && [ "$(cat "$1/.fetched")" = "$3" ] && return
  rm -rf "$1"
  mkdir -p "$1"
  git -C "$1" init -q
  git -C "$1" fetch -q --depth 1 "$2" "$3" || git -C "$1" fetch -q --depth 1 "${4:?$1: $3 not at $2}" "$3"
  git -C "$1" checkout -q FETCH_HEAD
  echo "$1: $(git -C "$1" rev-parse HEAD)"
}
done_() { echo "$2" > "$1/.fetched"; }

get volk https://github.com/zeux/volk 0b17a763ba5643e32da1b2152f8140461b3b7345; done_ volk 0b17a763ba5643e32da1b2152f8140461b3b7345
get glslang https://github.com/KhronosGroup/glslang refs/tags/16.1.0; done_ glslang refs/tags/16.1.0
get spirv_reflect https://github.com/KhronosGroup/SPIRV-Reflect refs/tags/vulkan-sdk-1.4.328.0; done_ spirv_reflect refs/tags/vulkan-sdk-1.4.328.0
get vma https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator refs/tags/v3.3.0; done_ vma refs/tags/v3.3.0
get SDL3 https://github.com/libsdl-org/SDL refs/tags/release-3.4.18; done_ SDL3 refs/tags/release-3.4.18
get root/subprojects/nv2a_vsh_cpu https://github.com/xemu-project/nv2a_vsh_cpu 561fe80da57a881f89000256b459440c0178a7ce
done_ root/subprojects/nv2a_vsh_cpu 561fe80da57a881f89000256b459440c0178a7ce
get libslirp https://gitlab.freedesktop.org/slirp/libslirp.git 26be815b86e8d49add8c9a8b320239b9594ff03d https://github.com/qemu/libslirp
done_ libslirp 26be815b86e8d49add8c9a8b320239b9594ff03d
if [ ! -f adrenotools/.fetched ]; then
  get adrenotools https://github.com/bylaws/libadrenotools 8fae8ce254dfc1344527e05301e43f37dea2df80
  git -C adrenotools submodule -q update --init --recursive --depth 1
  git -C adrenotools apply "$here/tools/native/adrenotools-kgsl-context-priority.patch"
  done_ adrenotools 8fae8ce254dfc1344527e05301e43f37dea2df80
fi
