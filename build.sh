#!/bin/sh
set -eu
cd "$(dirname "$0")"
mkdir -p bin
prefix=x86_64-w64-mingw32
"$prefix-windres" --preprocessor="$prefix-gcc-posix" --preprocessor-arg=-E --preprocessor-arg=-xc src/app.rc -O coff -o bin/app.o
"$prefix-g++-posix" -std=c++17 -Wall -Wextra -Os -s -static -municode -DUNICODE -D_UNICODE -mwindows src/main.cpp bin/app.o -o MiniBin.exe -lshell32 -lole32 -luuid -ladvapi32 -lgdi32 -ldwmapi -lshcore
