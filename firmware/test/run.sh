#!/bin/sh
# Builds and runs every computer test. ARDUINOJSON can point at another copy.
set -e
cd "$(dirname "$0")/.."
JSON=${ARDUINOJSON:-.pio/libdeps/caster/ArduinoJson/src}
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT
FLAGS="-std=c++17 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Ilib/core/src -Ilib/ui/src -isystem $JSON"
for t in core cast files store; do
  g++ $FLAGS lib/core/src/*.cpp test/test_$t.cpp -o "$OUT/$t"
  "$OUT/$t"
done
g++ $FLAGS lib/core/src/core.cpp lib/ui/src/*.cpp test/render_screens.cpp -o "$OUT/screens"
"$OUT/screens" screens.ppm
