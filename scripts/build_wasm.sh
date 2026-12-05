#!/usr/bin/env bash
set -e

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

if ! command -v emcc &> /dev/null; then
    if [ -f "$DIR/.emsdk/emsdk_env.sh" ]; then
        source "$DIR/.emsdk/emsdk_env.sh"
    else
        echo "Emscripten not found in PATH or .emsdk."
        echo "Run ./scripts/setup_emsdk.sh or 'brew install emscripten' first."
        exit 1
    fi
fi

mkdir -p "$DIR/build-wasm"
mkdir -p "$DIR/web/dist"

echo "Configuring WebAssembly build with Emscripten..."
emcmake cmake -B "$DIR/build-wasm" -S "$DIR" -DCMAKE_BUILD_TYPE=Release

echo "Compiling WebAssembly module (lattice_wasm)..."
cmake --build "$DIR/build-wasm" --target lattice_wasm

cp "$DIR/build-wasm/lattice.js" "$DIR/web/dist/"
cp "$DIR/build-wasm/lattice.wasm" "$DIR/web/dist/"

echo "Wasm build successful! Artifacts written to web/dist/ (lattice.js, lattice.wasm)"
