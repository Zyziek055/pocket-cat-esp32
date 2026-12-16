#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
build=$(mktemp -d /tmp/tamagotchi-loop.XXXXXX)
trap 'rm -rf "$build"' EXIT
cp Tamagotchi/Tamagotchi.ino "$build/game.h"
cp Tamagotchi/PetState.{h,cpp} Tamagotchi/Lottery.h Tamagotchi/PhotoShuffle.h Tamagotchi/Minigame.h Tamagotchi/Minigames.cpp \
   Tamagotchi/HighScores.{h,cpp} Tamagotchi/{CatchGame,MouseHuntGame,EchoGame}.{h,cpp} \
   tests/pet_state/Preferences.h "$build/"
cp tests/integration/fakes.h "$build/Arduino.h"
for header in HardwareConfig Photos DisplayManager InputManager SoundManager CharacterManager VideoPlayer; do
  printf '#pragma once\n#include "Arduino.h"\n' > "$build/$header.h"
done
flags=(-std=c++17 -Wall -Wextra -Werror -I"$build")
games=("$build"/{Minigames,HighScores,CatchGame,MouseHuntGame,EchoGame}.cpp)

c++ "${flags[@]}" tests/integration/test.cpp "$build/PetState.cpp" "${games[@]}" -o "$build/test"
"$build/test"

c++ "${flags[@]}" tests/integration/echo_test.cpp "$build/EchoGame.cpp" -o "$build/echo"
"$build/echo"

for count in 0 1 2 3; do
  c++ "${flags[@]}" -DARDUINO_ARCH_ESP32 -DLOTTERY_TEST_COUNT="$count" -Itests/integration -Itests/power \
    tests/integration/lottery_test.cpp "$build/PetState.cpp" "${games[@]}" -o "$build/test"
  "$build/test"
done

# Visit a friend (Play list entry, fake VideoPlayer), with deep sleep and restore.
c++ "${flags[@]}" -DARDUINO_ARCH_ESP32 -Itests/integration -Itests/power \
  tests/integration/visit_test.cpp "$build/PetState.cpp" "${games[@]}" -o "$build/test"
"$build/test"
