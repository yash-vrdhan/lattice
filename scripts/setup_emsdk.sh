#!/usr/bin/env bash
set -e

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

if command -v emcc &> /dev/null; then
    echo "Emscripten already installed: $(emcc -v 2>&1 | head -n 1)"
    exit 0
fi

if [ -f "$DIR/.emsdk/emsdk_env.sh" ]; then
    echo "emsdk found in $DIR/.emsdk, activating..."
    source "$DIR/.emsdk/emsdk_env.sh"
    exit 0
fi

echo "Setting up portable emsdk in $DIR/.emsdk..."
git clone --depth 1 https://github.com/emscripten-core/emsdk.git "$DIR/.emsdk"
cd "$DIR/.emsdk"
./emsdk install latest
./emsdk activate latest
source "$DIR/.emsdk/emsdk_env.sh"
echo "emsdk setup complete!"
