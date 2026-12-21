#!/bin/sh
# Build the Phase 0 trace variant into obj-trace/ and opentyrian-trace.
# Upstream `make` is unaffected: the hooks compile to nothing without -DTYR_TRACE.
set -e
cd "$(dirname "$0")/.."
mkdir -p obj-trace
CF="-std=iso9899:1999 -O2 -DNDEBUG -DTARGET_UNIX -DTYRIAN_DIR=\"\\\"/nonexistent\\\"\" -DOPENTYRIAN_VERSION=\"\\\"fgx-trace\\\"\" -DTYR_TRACE -include src/trace_clock.h $(pkg-config sdl2 --cflags)"
for f in src/*.c; do
  o=obj-trace/$(basename "$f" .c).o
  if [ ! -f "$o" ] || [ "$f" -nt "$o" ] || [ src/trace.h -nt "$o" ]; then eval cc $CF -c -o "$o" "$f"; fi
done
cc -o opentyrian-trace obj-trace/*.o $(pkg-config sdl2 --libs) -lm
echo built opentyrian-trace
