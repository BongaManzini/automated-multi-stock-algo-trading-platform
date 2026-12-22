#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

# 1. Build C++20 engine if not already built
if [ ! -x "$ROOT_DIR/cpp/build/algo_engine" ]; then
  echo "[AlgoTerminal] Building C++20 Core Engine..."
  cmake -S "$ROOT_DIR/cpp" -B "$ROOT_DIR/cpp/build"
  cmake --build "$ROOT_DIR/cpp/build" -j"$(nproc)"
fi

# 2. Stage binary into kotlin/resources/common for native packaging
mkdir -p "$ROOT_DIR/kotlin/resources/common"
cp "$ROOT_DIR/cpp/build/algo_engine" "$ROOT_DIR/kotlin/resources/common/algo_engine"
chmod +x "$ROOT_DIR/kotlin/resources/common/algo_engine"

# 3. Launch standalone Kotlin Compose Desktop App (auto-starts C++ engine)
export ALGO_ENGINE_BIN="$ROOT_DIR/cpp/build/algo_engine"
cd "$ROOT_DIR/kotlin"
exec gradle run
