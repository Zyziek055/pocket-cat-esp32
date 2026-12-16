#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
binary=$(mktemp /tmp/tamagotchi-power.XXXXXX)
trap 'rm -f "$binary"' EXIT
c++ -std=c++17 -Wall -Wextra -Werror -DARDUINO_ARCH_ESP32 -Itests/power -Itests/pet_state -ITamagotchi tests/power/test.cpp Tamagotchi/PetState.cpp -o "$binary"
"$binary"
# Visit a friend daily lock (same clock and persistence as the lottery lock).
c++ -std=c++17 -Wall -Wextra -Werror -DARDUINO_ARCH_ESP32 -Itests/power -Itests/pet_state -ITamagotchi tests/power/visit_lock_test.cpp Tamagotchi/PetState.cpp -o "$binary"
"$binary"
