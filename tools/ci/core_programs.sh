#!/usr/bin/env bash
# nxdk's samples as Xbox disc images: core_programs.sh <out folder>
set -euo pipefail
out=$(mkdir -p "$1" && cd "$1" && pwd)
here=$(cd "$(dirname "$0")" && pwd)
sudo apt-get update -q > /dev/null
sudo apt-get install -y -q clang lld llvm flex bison make cmake > /dev/null
work=$(mktemp -d)
git clone -q --depth 1 --recurse-submodules --shallow-submodules https://github.com/XboxDev/nxdk.git "$work/nxdk"
cd "$work/nxdk"
git log -1 --format='nxdk %H %ad'
ls samples
cp -r "$here/xbox_bench" samples/bench
python3 "$here/xbox_scene.py" samples/mesh samples/scene
for k in full short; do python3 "$here/xbox_edges.py" samples/triangle "samples/edges-$k" "$k"; done
for k in 2 3; do python3 "$here/xbox_walls.py" samples/triangle "samples/walls-$k" "$k"; done
for k in 4 20; do python3 "$here/xbox_meshes.py" samples/triangle "samples/meshes-$k" "$k"; done
export NXDK_DIR=$PWD PATH="$PWD/bin:$PATH"
for s in bench scene walls-2 walls-3 meshes-4 meshes-20 edges-full edges-short hello triangle mesh sdl_image gamma-fade xaudio winapi_filefind; do
  [ -d "samples/$s" ] || continue
  echo "::group::$s"
  if make -C "samples/$s" -j"$(nproc)" > "$work/$s.log" 2>&1; then
    cp "$(ls samples/$s/*.iso | head -1)" "$out/$s.iso"
  else
    tail -30 "$work/$s.log"
  fi
  echo "::endgroup::"
done
ls -la "$out"
[ -f "$out/hello.iso" ]
