#!/usr/bin/env bash
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$SCRIPT_DIR"
QUDS_HOME="${QUDS_HOME:-/home/antigravity/MohammedAsaadAsaad/quds}"
QUDS="${QUDS:-$QUDS_HOME/build/quds}"

echo "==> Compiling 100% Pure Quds -> quds_wasm_demo.wasm (wasm32-unknown-unknown)"
QUDS_HOME="$QUDS_HOME" "$QUDS" build --target wasm32 --release --no-main -o quds_wasm_demo.wasm
ls -lh quds_wasm_demo.wasm
wc -c quds_wasm_demo.wasm
