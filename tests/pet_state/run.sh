#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
binary=$(mktemp /tmp/pet-state-tests.XXXXXX)
trap 'rm -f "$binary"' EXIT
c++ -std=c++11 -Wall -Wextra -Werror -Itests/pet_state -ITamagotchi Tamagotchi/PetState.cpp tests/pet_state/test.cpp -o "$binary"
"$binary"
