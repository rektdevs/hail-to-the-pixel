#!/usr/bin/env bash
# Builds the browser version into build-web/ (index.html, index.js, index.wasm, index.data).
# Requires the Emscripten SDK: https://emscripten.org/docs/getting_started/downloads.html
#   source /path/to/emsdk/emsdk_env.sh && ./web/build_web.sh
# Test locally with:  python3 -m http.server -d build-web 8000   then open http://localhost:8000
set -euo pipefail
cd "$(dirname "$0")/.."
emcmake cmake -S . -B build-web -DCMAKE_BUILD_TYPE=Release
cmake --build build-web -j
echo "Built: build-web/index.html"
