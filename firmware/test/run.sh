#!/bin/sh
# Builds and runs every computer test. ARDUINOJSON can point at another copy.
set -e
cd "$(dirname "$0")/.."
JSON=${ARDUINOJSON:-.pio/libdeps/caster/ArduinoJson/src}
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT
FLAGS="-std=c++17 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Wno-maybe-uninitialized -Ilib/core/src -Ilib/ui/src -isystem $JSON"
PIDS=
for t in core cast files store api clock; do
  (g++ $FLAGS lib/core/src/*.cpp test/test_$t.cpp -o "$OUT/$t" && "$OUT/$t") &
  PIDS="$PIDS $!"
done
for p in $PIDS; do wait "$p"; done
g++ $FLAGS lib/core/src/core.cpp lib/ui/src/*.cpp test/render_screens.cpp -o "$OUT/screens"
"$OUT/screens" screens.ppm
