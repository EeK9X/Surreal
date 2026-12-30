#!/bin/sh
# Builds Surreal.exe (x64, static, no runtime DLLs) with MinGW-w64. Usage: ./build.sh [debug]
set -e
cd "$(dirname "$0")"
mkdir -p build
CXX=${CXX:-x86_64-w64-mingw32-g++}
WINDRES=${WINDRES:-x86_64-w64-mingw32-windres}
OPT="-O2 -DNDEBUG"
[ "$1" = "debug" ] && OPT="-O0 -g"
$WINDRES -I res res/surreal.rc -O coff -o build/surreal_res.o
$CXX -std=c++17 $OPT -Wall -Werror=unused-function -Wno-missing-braces -Wno-misleading-indentation -municode -mwindows -static -static-libgcc -static-libstdc++ \
  src/util.cpp src/games.cpp src/catalog.cpp src/apply.cpp src/live.cpp src/tools.cpp src/measure.cpp src/hdr.cpp src/improve.cpp src/engines.cpp src/update.cpp src/ui.cpp src/views.cpp src/app.cpp src/tdialog.c build/surreal_res.o \
  -o build/Surreal.exe \
  -ld2d1 -ldwrite -lwindowscodecs -lole32 -luuid -lshell32 -lshlwapi -lcomctl32 -lcomdlg32 -ldwmapi -luxtheme -lwinhttp -lcrypt32 -lbcrypt -ldxgi -lversion -ladvapi32 -lgdi32 -luser32
[ "$1" = "debug" ] || x86_64-w64-mingw32-strip build/Surreal.exe
ls -la build/Surreal.exe
