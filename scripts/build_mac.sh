#!/usr/bin/env bash
# One-command local build on a Mac:  ./scripts/build_mac.sh
# Needs Xcode command line tools (xcode-select --install) and CMake (brew install cmake).
set -euo pipefail
cd "$(dirname "$0")/.."
cmake -B build -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
      -DTS_COPY_AFTER_BUILD=OFF
cmake --build build --config Release -j "$(sysctl -n hw.ncpu)"
bash ./scripts/make_dmg.sh
