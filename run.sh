#!/usr/bin/env bash
set -euo pipefail

# install ubuntu dependencies, if missing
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

# configure, build
cmake -B build
cmake --build build

# run (two clients + server)
./build/battleship & ./build/battleship & ./build/battleship_server