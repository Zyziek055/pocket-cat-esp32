#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
build=$(mktemp -d /tmp/tamagotchi-input.XXXXXX)
trap 'rm -rf "$build"' EXIT
c++ -std=c++17 -Wall -Wextra -Werror -Itests/input -ITamagotchi tests/input/test.cpp -o "$build/test"
"$build/test"
