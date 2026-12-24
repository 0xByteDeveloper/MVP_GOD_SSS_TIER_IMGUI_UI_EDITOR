#!/bin/bash
# IMGUI_GOD_SSSTIER uretimi - MinGW/GCC/clang bagimsiz derleme (x64)
# v7: ImGui SDK %APPDATA%\imgui_sdk'dan derlenir (projeye kopya yok)
set -e
cd "$(dirname "$0")"
mkdir -p Bin
CXX=${CXX:-}
if [ -z "$CXX" ]; then
  for c in x86_64-w64-mingw32-clang++ x86_64-w64-mingw32-g++-posix x86_64-w64-mingw32-g++ i686-w64-mingw32-g++; do
    command -v "$c" >/dev/null 2>&1 && CXX="$c" && break
  done
fi
[ -n "$CXX" ] || { echo 'MinGW derleyicisi bulunamadi (x86_64-w64-mingw32-g++)'; exit 1; }
SDK="${IMGOD_SDK:-}"
[ -n "$SDK" ] || SDK="${APPDATA//\\//}/imgui_sdk"
[ -f "$SDK/src/imgui.cpp" ] || { echo "ImGui SDK yok: $SDK (imgui_sdk.zip'i %APPDATA%'ya cikartin)"; exit 1; }
SRCS="main.cpp Form1.cpp $SDK/src/imgui.cpp $SDK/src/imgui_draw.cpp $SDK/src/imgui_tables.cpp $SDK/src/imgui_widgets.cpp $SDK/src/backends/imgui_impl_dx11.cpp $SDK/src/backends/imgui_impl_win32.cpp"
"$CXX" -O2 -std=c++17 -municode -mwindows -static -o Bin/SenkronV71.exe $SRCS  -I. -I"$SDK/include" -I"$SDK/include/backends" -ld3d11 -ldxgi -ld3dcompiler -ldwmapi -luuid -lole32 -lgdi32 -lwinmm -limm32
echo OK: Bin/SenkronV71.exe
