#!/usr/bin/env bash
# Compila tudo, roda os testes automaticos e monta o pacote.
# Requer: g++, x86_64-w64-mingw32-g++ (apt: g++-mingw-w64-x86-64-posix), zip.
set -euo pipefail
cd "$(dirname "$0")"
VER=0.2.0
B=build; rm -rf "$B"; mkdir -p "$B" release
WARN="-Wall -Wextra"

echo "== testes (nativo)"
g++ -std=c++17 -O2 $WARN -pthread tools/nettool.cpp src/core/session.cpp -o "$B/nettool"
[ "${SKIP_TESTS:-0}" = 1 ] || "$B/nettool" selftest

echo "== DLL e ferramentas (Windows x64)"
MW=x86_64-w64-mingw32-g++
$MW -std=c++17 -O2 $WARN -shared -static -static-libgcc -static-libstdc++ \
    src/dll/dllmain.cpp src/core/session.cpp -o "$B/erlocal.dll" -lws2_32 -lversion -lpsapi
$MW -std=c++17 -O2 $WARN -static -static-libgcc -static-libstdc++ \
    tools/nettool.cpp src/core/session.cpp -o "$B/erlocal-nettool.exe" -lws2_32
$MW -std=c++17 -O2 -static tools/fakegame.cpp -o "$B/eldenring.exe"   # so para testes, nao vai no pacote
x86_64-w64-mingw32-strip "$B/erlocal.dll" "$B/erlocal-nettool.exe"

echo "== pacote"
P="$B/SeamlessLocal-$VER-teste"
mkdir -p "$P/ME2-copiar/SeamlessLocal" "$P/ferramentas"
cp "$B/erlocal.dll" package/SeamlessLocal/erlocal.ini package/SeamlessLocal/signatures.ini "$P/ME2-copiar/SeamlessLocal/"
cp package/config_eldenring.toml "$P/ME2-copiar/"
cp "$B/erlocal-nettool.exe" "$P/ferramentas/"
cp package/LEIA-ME.txt "$P/"
(cd "$B" && zip -qr "../release/SeamlessLocal-$VER-teste.zip" "SeamlessLocal-$VER-teste")
sha256sum "release/SeamlessLocal-$VER-teste.zip"
