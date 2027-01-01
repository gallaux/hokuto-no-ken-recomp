#!/bin/sh
# SDL3 for Linux or macOS, the version this port is tested with: sdl.sh FOLDER
set -eu
out=$1 tag=release-3.4.22 commit=4efb4a0d95e8187a77f2574d197e6843e483c5bf
work=$(mktemp -d)
git -c advice.detachedHead=false clone -q --depth 1 --branch "$tag" https://github.com/libsdl-org/SDL.git "$work/sdl"
test "$(git -C "$work/sdl" rev-parse HEAD)" = "$commit"
cmake -S "$work/sdl" -B "$work/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$out" \
    -DCMAKE_OSX_DEPLOYMENT_TARGET="${MACOSX_DEPLOYMENT_TARGET:-13.3}" -DSDL_STATIC=OFF -DSDL_TEST_LIBRARY=OFF -DSDL_TESTS=OFF \
    -DSDL_EXAMPLES=OFF
cmake --build "$work/build" -j 4
cmake --install "$work/build"
rm -rf "$work"
