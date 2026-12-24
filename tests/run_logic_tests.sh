#!/bin/bash
# run_logic_tests.sh — taşınabilir mantık testleri (Wine gerektirmez)
# test_v71_sync.cpp + test_v7_logic.cpp + yeni v7.2 kontrolleri
set -e
cd "$(dirname "$0")/.."
SRC="src/imgod.cpp src/json.cpp src/catalog.cpp src/model.cpp src/forms.cpp src/theme.cpp src/vsint.cpp src/sdkint.cpp src/projmgr.cpp src/codegen.cpp src/objstyle.cpp"
IMG="imgui/imgui.cpp imgui/imgui_draw.cpp imgui/imgui_tables.cpp imgui/imgui_widgets.cpp"

echo "== v7.1 senkron mantık testleri =="
g++ -std=c++17 -Isrc -Iimgui -o /tmp/test_v71 tests/test_v71_sync.cpp $SRC $IMG
/tmp/test_v71 | tail -6

if [ -f tests/test_v7_logic.cpp ]; then
    echo "== v7 mantık testleri =="
    g++ -std=c++17 -Isrc -Iimgui -o /tmp/test_v7 tests/test_v7_logic.cpp $SRC $IMG
    /tmp/test_v7 | tail -6
fi
if [ -f tests/test_v72_logic.cpp ]; then
    echo "== v7.2 mantık testleri =="
    g++ -std=c++17 -Isrc -Iimgui -o /tmp/test_v72 tests/test_v72_logic.cpp $SRC $IMG
    /tmp/test_v72 | tail -40
fi
if [ -f tests/test_v73_logic.cpp ]; then
    echo "== v7.3 mantık testleri (form geçişi API + fw göçü) =="
    g++ -std=c++17 -Isrc -Iimgui -o /tmp/test_v73 tests/test_v73_logic.cpp $SRC $IMG
    /tmp/test_v73 | tail -40
fi
echo "OK: mantık testleri tamam"
if [ -f tests/test_v74_logic.cpp ]; then
    echo "== v7.4 mantık testleri (IMOD + Panel + açılış formu + CloseForm) =="
    g++ -std=c++17 -Isrc -Iimgui -o /tmp/test_v74 tests/test_v74_logic.cpp $SRC $IMG
    /tmp/test_v74 | tail -50
fi
if [ -f tests/test_v76_matrix.cpp ]; then
    echo "== v7.6 matris testleri =="
    # argüman = backend indeksi (0=DX11 .. 4=OpenGL3) — argümansız segfault ediyordu (v7.9 düzeltmesi)
    for B in 0 1 2 4; do
        g++ -std=c++17 -Isrc -Iimgui -o /tmp/test_v76m tests/test_v76_matrix.cpp $SRC $IMG
        /tmp/test_v76m $B | tail -5
        [ "${PIPESTATUS[0]}" = "0" ] || exit 1
    done
fi
if [ -f tests/test_v77_logic.cpp ]; then
    echo "== v7.7 mantık testleri (EXE/DLL + kapanış çöküşü) =="
    g++ -std=c++17 -Isrc -Iimgui -o /tmp/test_v77 tests/test_v77_logic.cpp $SRC $IMG
    /tmp/test_v77 | tail -60
fi
if [ -f tests/test_v78_logic.cpp ]; then
    echo "== v7.8 mantık testleri (DLL + Panel: VAR = oyun penceresi içi) =="
    g++ -std=c++17 -Isrc -Iimgui -o /tmp/test_v78 tests/test_v78_logic.cpp $SRC $IMG
    /tmp/test_v78
fi
if [ -f tests/test_v79_logic.cpp ]; then
    echo "== v7.9 mantık testleri (F9 Panel VAR/YOK + alt-tab düzeltmesi) =="
    g++ -std=c++17 -Isrc -Iimgui -o /tmp/test_v79 tests/test_v79_logic.cpp $SRC $IMG
    /tmp/test_v79
fi
