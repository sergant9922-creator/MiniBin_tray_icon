#!/usr/bin/env bash
# Build an isolated candidate without touching the published 1.0 directory.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p bin
work=$(mktemp -d "$PWD/bin/check.XXXXXXXX")
echo "Build directory: $work"
cp -R build.sh src tests installer icons MiniBin.ini README.md "$work/"
cd "$work"
sh build.sh
x86_64-w64-mingw32-g++-posix -std=c++17 -DUNICODE -D_UNICODE -static \
    tests/check.cpp -o check.exe -lshell32 -lole32 -luuid -ladvapi32 -lgdi32 -ldwmapi -lshcore
mkdir 1.0
makensis -V2 -NOCD installer/setup.nsi
zip -qr 1.0/Portable.zip MiniBin.exe MiniBin.ini icons README.md
unzip -tq 1.0/Portable.zip
(cd 1.0 && sha256sum SetupW64.exe Portable.zip > SHA256SUMS.txt && sha256sum -c SHA256SUMS.txt)
wine=${WINE:-wine}
"$wine" check.exe
"$wine" MiniBin.exe --check
echo 'PASS: app, tests, icons and package build'
