#!/bin/bash
# run_v83_only.sh — v8.3 DİYALOG Z-SIRASI e2e testi
# Kullanım: ./run_v83_only.sh [exe]   (varsayılan: Bin/imgod_editor_x64.exe)
#   1. exe = RED derleme  → order=0 (panel arkada) + bit=x64 (tık formu seçti) BEKLENİR
#   2. exe = GREEN derleme → order=1 (panel üstte)  + bit=x86 (tık panelE ulaştı) BEKLENİR
set -u
cd /home/z/my-project/work/god_editor
export WINEPREFIX=/tmp/my-project/work/.wine64
export DISPLAY=:97
WINE=/tmp/my-project/tools/bin/wine85
EXE=$(realpath ${1:-Bin/imgod_editor_x64.exe})
EXPECT=${2:-green}   # red | green

pkill -f "Xvfb :97" 2>/dev/null; sleep 0.5
Xvfb :97 -screen 0 1680x960x24 > /tmp/xvfb_v83.log 2>&1 &
XPID=$!
trap 'kill $XPID 2>/dev/null' EXIT
sleep 1.5

rm -f Bin/v83_*.txt Bin/v83_z_panel.bmp
rm -rf Bin/V7Projeler/V83Zemin

( cd /home/z/my-project/work/god_editor/Bin && timeout 120 "$WINE" "$EXE" --selftest ../tests/test_v83_z.txt > /tmp/wine_v83.log 2>&1 ) &
TPID=$!
# panel açılıp tıklama tamamlanana dek bekle, sonra Xvfb kökünden yakala
# (uygulama içi screenshot komutu Wine+DX11'de siyah çıkar → x11snap)
sleep 22
/home/z/my-project/scripts/x11snap Bin/v83_z_panel.bmp :97 >/dev/null 2>&1
sleep 2
kill $TPID 2>/dev/null; sleep 0.7
timeout 12 "$WINE" -k >/dev/null 2>&1
timeout 12 /tmp/my-project/tools/__debroot/usr/lib/wine/wineserver64 -k >/dev/null 2>&1
pkill -9 -f imgod_editor >/dev/null 2>&1
sleep 0.5

PASS=0; FAIL=0; FAILED=()
check() {
    if eval "$2" >/dev/null 2>&1; then echo "  [PASS] $1"; PASS=$((PASS+1))
    else echo "  [FAIL] $1"; FAIL=$((FAIL+1)); FAILED+=("$1"); fi
}

if [ "$EXPECT" = "red" ]; then
    echo "=== v8.3 z-sırası RED testi (düzeltilmeden önce hata VAR OLMALI) ==="
    check "HATA KANITI: panel formun arkasında (order=0)" 'grep -q "order=0" Bin/v83_z.txt'
    check "HATA KANITI: tık form tarafından yutuldu (bit=x86 kaldı)" 'grep -q "bit=x86" Bin/v83_click.txt'
    echo "SONUÇ(RED): $PASS PASS / $FAIL FAIL — hata bu derlemede VAR (beklenen)"
else
    echo "=== v8.3 z-sırası GREEN testi (düzeltme sonrası) ==="
    check "z-sırası: panel formun ÜSTÜNDE (order=1)" 'grep -q "order=1" Bin/v83_z.txt'
    check "z-sırası: 2. ölçüm de üstte (kalıcı — order=1)" 'grep -q "order=1" Bin/v83_z2.txt'
    check "ETKİLEŞİM: form bölgesindeki x64 tıkı panelE ulaştı (bit=x64)" 'grep -q "bit=x64" Bin/v83_click.txt'
    check "GÖRSEL: ekran görüntüsü alındı VE dolu (v83_z_panel.bmp)" '[ -s Bin/v83_z_panel.bmp ] && [ "$(python3 -c "from PIL import Image; import numpy as np; print(int(np.array(Image.open(\"Bin/v83_z_panel.bmp\").convert(\"RGB\")).mean()))" 2>/dev/null)" -gt 3 ]'
    echo "SONUÇ(GREEN): $PASS PASS / $FAIL FAIL"
    [ $FAIL -gt 0 ] && printf 'BAŞARISIZ: %s\n' "${FAILED[*]}" && exit 1
    echo "v8.3 Z-SIRASI TESTLERİ GEÇTİ"
fi
