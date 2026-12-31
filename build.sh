#!/bin/sh
# Cross-compile Knights of the Sky Enhanced for Windows (x86-64) with mingw-w64,
# a static SDL3 and a static Munt (libmt32emu); then the test runner without a
# window (Linux): build/headless <gamedir> <ms> <script>
set -e
CC=${CC:-x86_64-w64-mingw32-gcc}
CXX=${CXX:-x86_64-w64-mingw32-g++}
RC=${RC:-x86_64-w64-mingw32-windres}
SDL=${SDL:-/opt/sdl3-win}
C=core
CORE_SOUND="mt32"
GAME_SRC="src/game.c src/patch.c src/offer.c src/manual.c src/mouse.c src/world.c src/trees.c src/shape.c src/effects.c src/damage.c src/engine.c src/traffic.c src/smooth.c src/replay.c src/light.c src/orders.c src/title.c src/gyro.c src/exact.c src/mt32.c src/hires.c src/menu.c"
MT32=${MT32:-/opt/mt32emu-win}
. $C/core.sh   # CORE_INC, CORE_SRC, CORE_HEADLESS_SRC, CORE_LIBS
mkdir -p build/win build/obj-win build/obj-lin
$RC -I src src/game.rc -O coff -o build/win/res.o
objs=""
for f in $CORE_SRC $GAME_SRC; do
  o=build/obj-win/$(echo $f | tr '/' '_' | sed 's/\.c$/.o/')
  $CC -O2 -std=gnu11 -Wall -Wno-unused-function -Wno-misleading-indentation -Wno-format-truncation -DKOTS_WINDOW -I$SDL/include $CORE_INC -Isrc -c $f -o $o
  objs="$objs $o"
done
$CXX -o build/win/KOTS-Enhanced.exe $objs build/win/res.o $SDL/lib/libSDL3.a $CORE_LIBS \
  -lm -luser32 -lgdi32 -lwinmm -lwinhttp -lshlwapi -limm32 -lole32 -loleaut32 \
  -lversion -luuid -ladvapi32 -lsetupapi -lshell32 -ldinput8 -mwindows -static -static-libgcc -static-libstdc++
echo "built build/win/KOTS-Enhanced.exe"
MT32=${MT32_LIN:-/opt/mt32emu-lin}
. $C/core.sh
objs=""
for f in $CORE_HEADLESS_SRC $GAME_SRC; do
  o=build/obj-lin/$(echo $f | tr '/' '_' | sed 's/\.c$/.o/')
  cc -O2 -std=gnu11 -w $CORE_INC -Isrc -c $f -o $o
  objs="$objs $o"
done
g++ -o build/headless $objs $CORE_LIBS -lm && echo "built build/headless"
