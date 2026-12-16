#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
bash tests/input/run.sh
bash tests/pet_state/run.sh
bash tests/power/run.sh
binary=$(mktemp /tmp/tamagotchi-display.XXXXXX)
trap 'rm -f "$binary"' EXIT
display_flags=(-std=c++17 -Wall -Wextra -Werror -Itests/display_stubs -ITamagotchi)
display_sources=(Tamagotchi/DisplayManager.cpp Tamagotchi/PhotoRenderer.cpp)
c++ "${display_flags[@]}" tests/display_test.cpp "${display_sources[@]}" Tamagotchi/CharacterManager.cpp -lturbojpeg -o "$binary"
"$binary"
bash tests/integration/run.sh

python3 tools/generate_sprite_masks.py --check
python3 tests/sprite_mask_generator_test.py
python3 tests/photo_converter_test.py
python3 tests/video_converter_test.py
c++ "${display_flags[@]}" tests/photo_renderer_test.cpp Tamagotchi/PhotoRenderer.cpp -lturbojpeg -o "$binary"
"$binary"
# media.bin header/index/audio validation; also parses build/media.bin when present.
c++ "${display_flags[@]}" tests/video_format_test.cpp Tamagotchi/PhotoRenderer.cpp -lturbojpeg -o "$binary"
"$binary" build/media.bin
c++ "${display_flags[@]}" tests/sprite_matte_test.cpp "${display_sources[@]}" Tamagotchi/Sprites.cpp -lturbojpeg -o "$binary"
"$binary"

c++ "${display_flags[@]}" tests/pet_palette_test.cpp "${display_sources[@]}" Tamagotchi/Sprites.cpp -lturbojpeg -o "$binary"
"$binary"
