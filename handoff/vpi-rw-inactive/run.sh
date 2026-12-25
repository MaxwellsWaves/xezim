#!/bin/sh
# Usage: run.sh [xezim binary] [xezim source tree]
# Defaults: this checkout and its target/release/xezim.
# Exits 0 if all three steps happen at time 0, 1 if the bug is present, 2 if it could not run.
HERE=$(cd "$(dirname "$0")" && pwd) || exit 2
SRC=$(realpath "${2:-$HERE/../..}") || exit 2
X=$(realpath "${1:-$SRC/target/release/xezim}") || exit 2
[ -x "$X" ] || { echo "no xezim binary at $X" >&2; exit 2; }
TMP=$(mktemp -d) || exit 2
trap 'rm -rf "$TMP"' EXIT
cd "$HERE" || exit 2
cc -shared -fPIC -Wall -I "$SRC/include" drv.c -o "$TMP/drv.so" || exit 2
rc=0
for f in top.sv top_later.sv; do
  got=$("$X" --vpi-lib "$TMP/drv.so" --no-cache -s top $f 2>&1 | grep '^T|' | tr '\n' ' ')
  if [ "$got" = "T|1|0 T|2|0 T|3|0 " ]; then echo "PASS $f: $got"; else echo "FAIL $f: $got"; rc=1; fi
done
exit $rc
