#!/usr/bin/env bash
# From WSL or Linux, pass one or more converted .ffdlc files as arguments.
set -euo pipefail
if [ "$#" -lt 1 ]; then echo 'Supply a converted Director’s Cut pack' >&2; exit 2; fi
packs=()
for pack in "$@"; do packs+=("$(realpath "$pack")"); done
cd "$(dirname "$0")/../psp"
export PSPDEV="${PSPDEV:-$HOME/pspdev}"
export PATH="$PSPDEV/bin:$PATH"
mkdir -p build
flags=(-std=c11 -O2 -Wall -Wextra -Werror -Isrc -Igenerated)
# Keep the long deterministic pad runs at the same optimization as the
# main campaign. The checked loader, meal and render tests run below.
gcc "${flags[@]}" tests/playthrough.c src/levels.c src/profile.c src/records.c -lm -o build/dc_playthrough
if [ "${SANITIZE:-0}" = 1 ]; then
    flags+=(-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
fi
gcc "${flags[@]}" tests/test_dc_game.c src/levels.c src/profile.c src/records.c -lm -o build/test_dc_game
gcc "${flags[@]}" tests/test_dc_loader.c src/levels.c -lm -o build/test_dc_loader
gcc "${flags[@]}" -ffunction-sections -Wl,--gc-sections -isystem "$(psp-config --pspsdk-path)/include" \
    tests/test_render.c src/game.c src/levels.c src/profile.c src/records.c -lm -o build/test_dc_render
for pack in "${packs[@]}"; do
    echo "Checking $(basename "$pack")"
    build/test_dc_loader "$pack"
    build/test_dc_game "$pack"
    build/test_dc_render "$pack"
    build/dc_playthrough dist/FeedingFrenzy/levels.bin --dc "$pack"
done
