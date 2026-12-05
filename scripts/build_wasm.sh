#!/usr/bin/env bash
# Builds the WebAssembly module into web/dist/.
#   scripts/build_wasm.sh           # build-wasm/      -> web/dist/lattice.{js,wasm}
#   scripts/build_wasm.sh --simd    # build-wasm-simd/ -> web/dist/lattice_simd.{js,wasm} (-msimd128)
# Equivalent CMake preset: `cmake --preset wasm` (needs EMSDK or an emcmake toolchain).
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

SIMD=OFF
BUILD="$DIR/build-wasm"
SUFFIX=""
if [ "${1:-}" = "--simd" ]; then
    SIMD=ON
    BUILD="$DIR/build-wasm-simd"
    SUFFIX="_simd"
fi

if ! command -v emcc &> /dev/null; then
    if [ -f "$DIR/.emsdk/emsdk_env.sh" ]; then
        # shellcheck disable=SC1091
        source "$DIR/.emsdk/emsdk_env.sh"
    else
        echo "Emscripten not found in PATH or .emsdk."
        echo "Run ./scripts/setup_emsdk.sh or 'brew install emscripten' first."
        exit 1
    fi
fi

mkdir -p "$DIR/web/dist"

echo "Configuring WebAssembly build (SIMD=$SIMD)..."
emcmake cmake -B "$BUILD" -S "$DIR" -DCMAKE_BUILD_TYPE=Release -DLATTICE_WASM_SIMD="$SIMD" >/dev/null

echo "Compiling lattice_wasm..."
cmake --build "$BUILD" --target lattice_wasm -j

cp "$BUILD/lattice.js" "$DIR/web/dist/lattice$SUFFIX.js"
cp "$BUILD/lattice.wasm" "$DIR/web/dist/lattice$SUFFIX.wasm"
# The glue loads "lattice.wasm" by name; point the SIMD variant at its own file.
if [ -n "$SUFFIX" ]; then
    sed -i.bak "s/lattice\.wasm/lattice${SUFFIX}.wasm/g" "$DIR/web/dist/lattice$SUFFIX.js"
    rm -f "$DIR/web/dist/lattice$SUFFIX.js.bak"
fi

echo
echo "Artifacts in web/dist/ (raw / gzip -9 bytes):"
for f in "lattice$SUFFIX.wasm" "lattice$SUFFIX.js"; do
    raw=$(wc -c < "$DIR/web/dist/$f" | tr -d ' ')
    gz=$(gzip -9 -c "$DIR/web/dist/$f" | wc -c | tr -d ' ')
    printf '  %-20s %9s  %9s\n' "$f" "$raw" "$gz"
done
