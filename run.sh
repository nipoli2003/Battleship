#!/usr/bin/env bash
set -euo pipefail

# install ubuntu dependencies only when missing
if command -v apt-get >/dev/null 2>&1; then
  pkgs=(
    build-essential cmake ninja-build pkg-config
    libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev
    libgl1-mesa-dev libasound2-dev
    libssl-dev
  )
  missing=()
  for pkg in "${pkgs[@]}"; do
    dpkg-query -W -f='${Status}\n' "$pkg" 2>/dev/null | grep -q "install ok installed" || missing+=("$pkg")
  done
  if ((${#missing[@]} > 0)); then
    sudo apt-get update
    sudo apt-get install -y --no-install-recommends "${missing[@]}"
  fi
fi

# configure, build, and test
cmake -B build
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure

# start server in background, ensure it stops when script exits
./build/battleship_server &
SERVER_PID=$!
trap 'kill $SERVER_PID 2>/dev/null || true' EXIT

# start two clients and wait for them to close
./build/battleship &
./build/battleship &
wait