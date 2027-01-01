#!/bin/sh
# Builds build/game/hnk_boot on Linux or macOS. Needs a C++20 compiler, CMake, Ninja and git. SDL3 is fetched and built
# the first time, into build/sdl; SDL3_DIR names one that is there already.
set -eu
cd "$(dirname "$0")"
if [ -z "${SDL3_DIR:-}" ]; then
    [ -d build/sdl/lib ] || [ -d build/sdl/lib64 ] || sh packaging/sdl.sh "$PWD/build/sdl"
    set -- "-DCMAKE_PREFIX_PATH=$PWD/build/sdl"
else
    set -- "-DSDL3_DIR=$SDL3_DIR"
fi
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DDREAM_RENDERER=ON -DDREAM_BUILD_TESTS=OFF -DDREAM_NETPLAY=ON \
    -DDREAM_RUNTIME_INTERPRETER=ON "$@"
cmake --build build --target hnk_boot --parallel
