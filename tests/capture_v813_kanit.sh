#!/bin/bash
# capture_v813_kanit.sh — v8.12 SIRALI DURAK görsel kanıtı:
# draghold sırasında kılavuz çizgisi ekranda KALIR → x11snap dışarıdan X11
# görüntüsü alır (SelftestShotBmp bu ortamda siyah verir — swap chain GDI'dan
# okunamıyor; v8.10'dan beri kanıt yöntemi x11snap'tir).
# Kullanım: ./capture_v813_kanit.sh <script.txt> <çıktı.bmp> [saniye-bekle]
set -u
SCRIPT="$1"; OUT="$2"; SLEEP="${3:-8}"
cd "$(dirname "$0")/.."
export WINEPREFIX=/tmp/my-project/work/.wine64
export DISPLAY=:97
WINE=/tmp/my-project/tools/bin/wine85
WSRV=/tmp/my-project/tools/bin/wineserver64
SNAP=/home/z/my-project/scripts/x11snap

pkill -f "Xvfb :97" 2>/dev/null; sleep 0.5
Xvfb :97 -screen 0 1680x960x24 > /tmp/xvfb_kanit.log 2>&1 &
XPID=$!
sleep 1.5

(cd Bin && rm -f state_*.imgod state_*.txt && timeout 120 "$WINE" ./imgod_editor_x64.exe --selftest "$SCRIPT" > /tmp/wine_kanit.log 2>&1) &
WPID=$!
sleep "$SLEEP"
DISPLAY=:97 "$SNAP" "$OUT" :97
sleep 0.5
kill $WPID 2>/dev/null; sleep 0.7
timeout 12 "$WINE" -k >/dev/null 2>&1
timeout 12 "$WSRV" -k >/dev/null 2>&1
pkill -9 -f imgod_editor_x64 >/dev/null 2>&1
kill $XPID 2>/dev/null
echo "OK: $OUT"
