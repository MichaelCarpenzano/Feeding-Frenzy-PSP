#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../psp"
export PSPDEV="${PSPDEV:-$HOME/pspdev}"
export PATH="$PSPDEV/bin:$PATH"
for exe in psp-gcc psp-config psp-prxgen pack-pbp mksfoex make gcc; do
    command -v "$exe" >/dev/null || { echo "Missing $exe. Check PSPDEV=$PSPDEV." >&2; exit 1; }
done
psp-gcc --version | head -1
test "$(psp-gcc -dumpmachine)" = psp
for file in art.bin type.bin sound.bin levels.bin; do test -s "dist/FeedingFrenzy/$file"; done
mkdir -p build
gcc -std=c11 -O2 -Wall -Wextra -Werror -Isrc tests/test_game.c src/levels.c src/profile.c src/records.c -lm -o build/test_game
build/test_game
gcc -std=c11 -O2 -Wall -Wextra -Werror -Isrc tests/test_session.c src/game.c src/levels.c src/profile.c src/records.c -lm -o build/test_session
build/test_session
gcc -std=c11 -O2 -Wall -Wextra -Werror -Isrc tests/test_presentation.c src/game.c src/levels.c src/profile.c src/records.c -lm -o build/test_presentation
build/test_presentation
gcc -std=c11 -O2 -Wall -Wextra -Werror -Isrc -Igenerated tests/test_fish_anim.c src/levels.c src/profile.c src/records.c -lm -o build/test_fish_anim
build/test_fish_anim
gcc -std=c11 -O2 -Wall -Wextra -Werror -ffunction-sections -Wl,--gc-sections \
    -isystem "$(psp-config --pspsdk-path)/include" -Isrc -Igenerated \
    tests/test_render.c src/game.c src/levels.c src/profile.c src/records.c -lm -o build/test_render
build/test_render
gcc -std=c11 -O2 -Wall -Wextra -Werror -ffunction-sections -Wl,--gc-sections \
    -isystem "$(psp-config --pspsdk-path)/include" -Isrc -Igenerated \
    tests/test_effects.c src/game.c src/levels.c src/profile.c src/records.c -lm -o build/test_effects
build/test_effects
gcc -std=c11 -O2 -Wall -Wextra -Werror -ffunction-sections -Wl,--gc-sections \
    -isystem "$(psp-config --pspsdk-path)/include" -Isrc -Igenerated \
    tests/test_transitions.c src/game.c src/levels.c src/profile.c src/records.c -lm -o build/test_transitions
build/test_transitions
gcc -std=c11 -O2 -Wall -Wextra -Werror -Isrc tests/test_motion.c src/levels.c src/profile.c src/records.c -lm -o build/test_motion
build/test_motion
gcc -std=c11 -O2 -Wall -Wextra -Werror -Isrc tests/playthrough.c src/levels.c src/profile.c src/records.c -lm -o build/playthrough
build/playthrough
gcc -std=c11 -O2 -Wall -Wextra -Werror -Isrc tests/test_records.c src/records.c src/profile.c -o build/test_records
(cd build && ./test_records)
gcc -std=c11 -O2 -Wall -Wextra -Werror -Isrc tests/test_savedata.c src/savedata.c src/profile.c src/records.c -o build/test_savedata
(cd build && ./test_savedata)
gcc -std=c11 -O2 -Wall -Wextra -Werror -Isrc tests/test_profile.c src/profile.c src/records.c -o build/test_profile
(cd build && ./test_profile)
gcc -std=c11 -O2 -Wall -Wextra -Werror -Isrc tests/test_mixer.c src/mixer.c -o build/test_mixer
build/test_mixer
make -C build -f ../Makefile -j4
psp-size build/frenzy.elf
cp build/EBOOT.PBP dist/FeedingFrenzy/EBOOT.PBP
if [ "${1:-}" = "--qa" ]; then
    mkdir -p build-qa/game
    make -C build-qa -f ../Makefile QA=1 -j4
    cp build-qa/EBOOT.PBP dist/FeedingFrenzy/{levels,art,type,sound}.bin build-qa/game/
fi
