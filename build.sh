#!/bin/sh
# Cross-compile for Windows x64 from Linux (needs gcc-mingw-w64 + nsis).
set -e
cd "$(dirname "$0")"
OUT=${OUT:-build}
mkdir -p "$OUT" "$OUT/shim"
echo '#include <windows.h>'  > "$OUT/shim/Windows.h"
echo '#include <setupapi.h>' > "$OUT/shim/SetupAPI.h"
CC=x86_64-w64-mingw32-gcc
CXX=x86_64-w64-mingw32-g++
$CXX -O2 -std=c++17 -c -I"$OUT/shim" -Ithird_party/ViGEmClient/include \
     third_party/ViGEmClient/src/ViGEmClient.cpp -o "$OUT/vigem.o"
x86_64-w64-mingw32-windres -Isrc src/app.rc -O coff -o "$OUT/app.res.o"
$CC -O2 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Wno-old-style-declaration -municode -mwindows -c \
    -Ithird_party/SDL3/include -Ithird_party/ViGEmClient/include src/main.c -o "$OUT/main.o"
$CC -O2 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Wno-old-style-declaration -municode -c -Ithird_party/SDL3/include -Ithird_party/ViGEmClient/include src/mapping.c -o "$OUT/mapping.o"
$CC -O2 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Wno-old-style-declaration -municode -c -Ithird_party/SDL3/include -Ithird_party/ViGEmClient/include src/ui.c -o "$OUT/ui.o"
$CC -O2 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Wno-old-style-declaration -municode -c -Ithird_party/SDL3/include -Ithird_party/ViGEmClient/include src/ui_main.c -o "$OUT/ui_main.o"
$CC -O2 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -municode -c src/updater.c -o "$OUT/updater.o"
$CXX -municode -mwindows -static -static-libgcc -static-libstdc++ -o "$OUT/SCJustWorks.exe" \
     "$OUT/main.o" "$OUT/mapping.o" "$OUT/ui.o" "$OUT/ui_main.o" "$OUT/updater.o" "$OUT/vigem.o" "$OUT/app.res.o" \
     third_party/SDL3/lib/libSDL3.dll.a -lsetupapi -lwinmm -lshell32 -luser32 -ladvapi32 -lwinhttp -lgdiplus -ldwmapi -lbcrypt
x86_64-w64-mingw32-strip "$OUT/SCJustWorks.exe"
cp third_party/SDL3/bin/SDL3.dll "$OUT/"
echo "built $OUT/SCJustWorks.exe"
cp third_party/ViGEmBus_Setup.exe "$OUT/"
if command -v makensis >/dev/null; then
  ABS_OUT=$(cd "$OUT" && pwd)
  VERSION=$(sed -n 's/#define APP_VERSION_STR *"\(.*\)"/\1/p' src/version.h)
  (cd installer && makensis -V2 -DVERSION="$VERSION" -DBUILD_DIR="$ABS_OUT" -DOUT_FILE="$ABS_OUT/SCJustWorks-Setup.exe" installer.nsi)
  echo "built $OUT/SCJustWorks-Setup.exe"
fi
