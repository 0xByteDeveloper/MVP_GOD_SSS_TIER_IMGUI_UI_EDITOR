#!/bin/bash
# v84_compile_dlls.sh — üretilen 5 DLL varyantını (dx8..dx12) MinGW ile DERLE
# (v8.4 backend-başlı DLL üretiminin gerçek derleme kanıtı; MSVC'ye ek güvence)
# Kullanım: bash tests/v84_compile_dlls.sh [x64|x86|both]   (varsayılan: both)
set -u
cd "$(dirname "$0")/.."
ARCH=${1:-both}
G64=/tmp/my-project/tools/__debroot/usr/bin/x86_64-w64-mingw32-g++-posix
G32=/tmp/my-project/tools/mingw/usr/bin/i686-w64-mingw32-g++-win32
SRC="src/imgod.cpp src/json.cpp src/catalog.cpp src/model.cpp src/forms.cpp src/theme.cpp src/vsint.cpp src/sdkint.cpp src/projmgr.cpp src/buildint.cpp src/codegen.cpp src/objstyle.cpp"
IMG="imgui/imgui.cpp imgui/imgui_draw.cpp imgui/imgui_tables.cpp imgui/imgui_widgets.cpp"

echo "== 1) her backend için DLL projesi üret =="
g++ -std=c++17 -Isrc -Iimgui -o /tmp/v84_gen tests/v84_gen_dlls.cpp $SRC $IMG || exit 1
/tmp/v84_gen /tmp/v84gen || exit 1

PASS=0; FAIL=0
compile_one() {   # <dx> <cxx> <arch-ad>
    local dx=$1 cxx=$2 ad=$3
    local d=/tmp/v84gen/$dx
    local sdk=/tmp/v84gen_work/Roaming/imgui_sdk
    local out=/tmp/v84gen/out_${dx}_${ad}.dll
    local srcs="$d/dllmain.cpp $d/Form1.cpp $d/Form2.cpp $sdk/src/imgui.cpp $sdk/src/imgui_draw.cpp $sdk/src/imgui_tables.cpp $sdk/src/imgui_widgets.cpp $sdk/src/backends/imgui_impl_win32.cpp"
    local libs="-luuid -lole32 -lgdi32 -lwinmm -limm32 -ldwmapi"
    local incs="-I$d -I$sdk/include -I$sdk/include/backends"
    case $dx in
        dx9)  srcs="$srcs $sdk/src/backends/imgui_impl_dx9.cpp";  libs="$libs -ld3d9";;
        dx10) srcs="$srcs $sdk/src/backends/imgui_impl_dx10.cpp"; libs="$libs -ld3d10 -ldxgi -ld3dcompiler";;
        dx11) srcs="$srcs $sdk/src/backends/imgui_impl_dx11.cpp"; libs="$libs -ld3d11 -ldxgi -ld3dcompiler";;
        dx12) srcs="$srcs $sdk/src/backends/imgui_impl_dx12.cpp"; libs="$libs -ld3d12 -ldxgi -ld3dcompiler";;
        dx8)  :;;   # backend cpp YOK — özel çizer dllmain'de
    esac
    if "$cxx" -O1 -std=c++17 -shared -o "$out" $srcs $incs $libs -DIMGUI_ASSERT_BT=1 > /tmp/v84_c_${dx}_${ad}.log 2>&1; then
        if [ -s "$out" ]; then
            echo "  [PASS] $dx $ad derlendi ($(stat -c%s "$out") bayt)"
            PASS=$((PASS+1)); return 0
        fi
    fi
    echo "  [FAIL] $dx $ad derlenemedi (log: /tmp/v84_c_${dx}_${ad}.log)"
    head -12 /tmp/v84_c_${dx}_${ad}.log | sed 's/^/        /'
    FAIL=$((FAIL+1)); return 1
}

echo "== 2) derleme (x64) =="
for dx in dx8 dx9 dx10 dx11 dx12; do
    [ "$ARCH" = "x86" ] && break
    compile_one $dx "$G64" x64
done
echo "== 3) derleme (x86 — Metin2 enjeksiyon bit'i!) =="
for dx in dx8 dx9 dx10 dx11 dx12; do
    [ "$ARCH" = "x64" ] && break
    compile_one $dx "$G32" x86
done

# v8.8: SCENE varyantları da derlensin — kullanıcı senaryosu budur (Metin2 +
# Panel: SCENE) ve v8.6/v8.7'de SCENE OLMAYAN dllmain'de koşulsuz sahne
# sembolleri (g_scFallReq/ScLog/...) kalıyordu → kancasız DLL derlenmiyordu.
# (Bu bölüm hem sahneli hem kancasız üretimi derleyerek ikisini de kilitler.)
echo "== 4) SCENE'li üretim (Panel: SCENE — Metin2 senaryosu) =="
/tmp/v84_gen /tmp/v84gen scene || exit 1
compile_one_scene() {   # <dx> <cxx> <arch-ad>
    local dx=$1 cxx=$2 ad=$3
    local d=/tmp/v84gen/$dx
    local sdk=/tmp/v84gen_work/Roaming/imgui_sdk
    local out=/tmp/v84gen/out_${dx}_scene_${ad}.dll
    local srcs="$d/dllmain.cpp $d/Form1.cpp $d/Form2.cpp $sdk/src/imgui.cpp $sdk/src/imgui_draw.cpp $sdk/src/imgui_tables.cpp $sdk/src/imgui_widgets.cpp $sdk/src/backends/imgui_impl_win32.cpp"
    local libs="-luuid -lole32 -lgdi32 -lwinmm -limm32 -ldwmapi"
    local incs="-I$d -I$sdk/include -I$sdk/include/backends"
    case $dx in
        dx9)  srcs="$srcs $sdk/src/backends/imgui_impl_dx9.cpp";  libs="$libs -ld3d9";;
        dx11) srcs="$srcs $sdk/src/backends/imgui_impl_dx11.cpp"; libs="$libs -ld3d11 -ldxgi -ld3dcompiler";;
        dx8)  :;;
    esac
    if "$cxx" -O1 -std=c++17 -shared -o "$out" $srcs $incs $libs -DIMGUI_ASSERT_BT=1 > /tmp/v84_c_${dx}_scene_${ad}.log 2>&1; then
        if [ -s "$out" ]; then
            echo "  [PASS] $dx scene $ad derlendi ($(stat -c%s "$out") bayt)"
            PASS=$((PASS+1)); return 0
        fi
    fi
    echo "  [FAIL] $dx scene $ad derlenemedi (log: /tmp/v84_c_${dx}_scene_${ad}.log)"
    head -12 /tmp/v84_c_${dx}_scene_${ad}.log | sed 's/^/        /'
    FAIL=$((FAIL+1)); return 1
}
[ "$ARCH" != "x86" ] && compile_one_scene dx8 "$G64" x64
[ "$ARCH" != "x64" ] && compile_one_scene dx8 "$G32" x86
[ "$ARCH" != "x86" ] && compile_one_scene dx11 "$G64" x64
[ "$ARCH" != "x64" ] && compile_one_scene dx9 "$G32" x86

echo "SONUÇ: $PASS PASS / $FAIL FAIL"
[ $FAIL -gt 0 ] && exit 1
echo "v8.8 DLL VARYANTLARI DERLENDI (kancasız + SAHNE'li)"
