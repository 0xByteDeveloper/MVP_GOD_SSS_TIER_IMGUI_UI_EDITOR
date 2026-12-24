#!/bin/bash
# run_logic_tests.sh — taşınabilir mantık testleri (Wine gerektirmez)
# test_v71_sync.cpp + test_v7_logic.cpp + yeni v7.2 kontrolleri
set -e
cd "$(dirname "$0")/.."
SRC="src/imgod.cpp src/json.cpp src/catalog.cpp src/model.cpp src/forms.cpp src/theme.cpp src/vsint.cpp src/sdkint.cpp src/projmgr.cpp src/buildint.cpp src/codegen.cpp src/objstyle.cpp"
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

if [ -f tests/test_v84_logic.cpp ]; then
    echo "== v8.4 mantık testleri (MEGA klasörleri + backend başlı DLL üretimi) =="
    g++ -std=c++17 -Isrc -Iimgui -o /tmp/test_v84 tests/test_v84_logic.cpp $SRC $IMG
    /tmp/test_v84 | tail -8
    [ "${PIPESTATUS[0]}" = "0" ] || exit 1
fi

if [ -f tests/test_v85_logic.cpp ]; then
    echo "== v8.5 mantık testleri (sahne çöküş düzeltmesi) =="
    g++ -std=c++17 -Isrc -Iimgui -o /tmp/test_v85 tests/test_v85_logic.cpp $SRC $IMG
    /tmp/test_v85 | tail -6
    [ "${PIPESTATUS[0]}" = "0" ] || exit 1
fi

if [ -f tests/test_v86_logic.cpp ]; then
    echo "== v8.6 mantık testleri (ÇÖKÜŞ ADLİ BİLİMİ + exe-desen bulucu) =="
    g++ -std=c++17 -Isrc -Iimgui -o /tmp/test_v86 tests/test_v86_logic.cpp $SRC $IMG
    /tmp/test_v86
    [ "${PIPESTATUS[0]}" = "0" ] || exit 1
fi

if [ -f tests/test_v87_logic.cpp ]; then
    echo "== v8.7 mantık testleri (UnlockRect ABI kök-neden düzeltmesi) =="
    g++ -std=c++17 -Isrc -Iimgui -o /tmp/test_v87 tests/test_v87_logic.cpp $SRC $IMG
    /tmp/test_v87 | tail -45
    [ "${PIPESTATUS[0]}" = "0" ] || exit 1
fi

if [ -f tests/test_v88_logic.cpp ]; then
    echo "== v8.8 mantık testleri (alt-tab koruması + yarım-kare kalkanı + snaplines) =="
    g++ -std=c++17 -Isrc -Iimgui -o /tmp/test_v88 tests/test_v88_logic.cpp $SRC $IMG
    /tmp/test_v88
    [ "${PIPESTATUS[0]}" = "0" ] || exit 1
fi

if [ -f tests/test_v89_logic.cpp ]; then
    echo "== v8.9 mantık testleri (snapline YÖN KURALI — üst/alt eşitsizlik düzeltmesi) =="
    # yalnız snap.h'e bağlı → tek dosya derleme (hızlı; canvas.cpp Mingw derlemesinde
    # ve kaynak işareti kontrollerinde doğrulanır)
    g++ -std=c++17 -Isrc -o /tmp/test_v89 tests/test_v89_logic.cpp
    /tmp/test_v89
    [ "${PIPESTATUS[0]}" = "0" ] || exit 1
fi
if [ -f tests/test_v810_logic.cpp ]; then
    echo "== v8.10 mantık testleri (çoklu kılavuz: eş boyut üst+alt/sol+sağ + ortaya hizası) =="
    g++ -std=c++17 -Isrc -o /tmp/test_v810 tests/test_v810_logic.cpp
    /tmp/test_v810
    [ "${PIPESTATUS[0]}" = "0" ] || exit 1
fi
if [ -f tests/test_v811_logic.cpp ]; then
    echo "== v8.11 mantık testleri (SIRALI durak: üst→orta→alt; yön beraberlikte) =="
    g++ -std=c++17 -Isrc -o /tmp/test_v811 tests/test_v811_logic.cpp
    /tmp/test_v811
    [ "${PIPESTATUS[0]}" = "0" ] || exit 1
fi
if [ -f tests/test_v812_logic.cpp ]; then
    echo "== v8.12 mantık testleri (SNAPLINE > GRID: 120x32+104x24 ORTA durak) =="
    g++ -std=c++17 -Isrc -o /tmp/test_v812 tests/test_v812_logic.cpp
    /tmp/test_v812
    [ "${PIPESTATUS[0]}" = "0" ] || exit 1
fi
if [ -f tests/test_v813_logic.cpp ]; then
    echo "== v8.13 mantık testleri (resize snap + rakip-analizi P0 düzeltmeleri) =="
    g++ -std=c++17 -Isrc -Iimgui -o /tmp/test_v813 tests/test_v813_logic.cpp $SRC $IMG
    /tmp/test_v813
    [ "${PIPESTATUS[0]}" = "0" ] || exit 1
fi
if [ -f tests/test_v811_focus.cpp ]; then
    echo "== v8.11 odak testleri (Ctrl+Z/Y → son değişen nesneye odak) =="
    g++ -std=c++17 -Isrc -Iimgui -o /tmp/test_v811f tests/test_v811_focus.cpp $SRC $IMG
    /tmp/test_v811f
    [ "${PIPESTATUS[0]}" = "0" ] || exit 1
fi
echo "OK: tum mantik testleri tamam"
