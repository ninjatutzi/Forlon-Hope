#!/usr/bin/env bash
# Forlon Hope - compile the game if needed and start it (Linux / macOS).
# Usage: ./play.sh [--rebuild] [game arguments...]
set -e
cd "$(dirname "$0")"
if [ ! -x ./ForlonHope ] || [ tools/launcher/launcher.cpp -nt ./ForlonHope ]; then
    echo "Building the launcher..."
    if command -v c++ >/dev/null 2>&1; then
        c++ -std=c++17 -O2 tools/launcher/launcher.cpp -o ForlonHope
    else
        echo "No C++ compiler found. Please install cmake and a C++ compiler (see README.md)." >&2
        exit 1
    fi
fi
exec ./ForlonHope "$@"
