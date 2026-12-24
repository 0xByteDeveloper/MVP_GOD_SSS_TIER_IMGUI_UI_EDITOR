#!/bin/bash
# run_v812_e2e.sh — v8.12 SNAPLINE > GRID e2e (Wine + Xvfb)
# Kullanıcı senaryosu: "buton1 120x32, buton2 104x24 → ORTALAMA olmuyor, sadece
# üst ve alt kenar oluyor; ORTA da olabilmeli." — IZGARA AÇIK (gerçek kullanım).
# 1) ORTA: 120x32 hedef + 104x24 sürüklenen, ham 322 → ORTA 324 (grid EZİLDİ)
# 2) ALT : aynı kurulum, ham 326 → ALT 328
# 3) TERS: sürüklenen 120x32 + hedef 104x24, ham 318 → ORTA 316 (grid dışı durak)
# 4) GRID: snap YOK iken klasik 8'lik yuvarlama KORUNUR (regresyon güvencesi)
set -u
cd "$(dirname "$0")/.."
export WINEPREFIX=/tmp/my-project/work/.wine64
export DISPLAY=:97
WINE=/tmp/my-project/tools/bin/wine85
WSRV=/tmp/my-project/tools/bin/wineserver64
EXE=Bin/imgod_editor_x64.exe

pkill -f "Xvfb :97" 2>/dev/null; sleep 0.5
Xvfb :97 -screen 0 1680x960x24 > /tmp/xvfb_v812.log 2>&1 &
XPID=$!
trap 'kill $XPID 2>/dev/null' EXIT
sleep 1.5

run_editor() {   # <selftest>
    (cd Bin && rm -f state_*.imgod state_*.txt && timeout 100 "$WINE" ./imgod_editor_x64.exe --selftest "$1" > /tmp/wine_v812.log 2>&1)
    local rc=$?
    sleep 0.7
    timeout 12 "$WINE" -k >/dev/null 2>&1
    timeout 12 "$WSRV" -k >/dev/null 2>&1
    pkill -9 -f imgod_editor_x64 >/dev/null 2>&1
    sleep 0.5
    cd /home/z/my-project/work/god_editor
    return $rc
}

PASS=0; FAIL=0
check() {
    if eval "$2" >/dev/null 2>&1; then echo "  [PASS] $1"; PASS=$((PASS+1));
    else echo "  [FAIL] $1"; FAIL=$((FAIL+1)); fi
}
Yof() {
    python3 -c "import json;d=json.load(open('$1'));c=[x for x in d['Forms'][0]['Ctrls'] if x['Name']=='$2'][0];print(c['Y'])"
}

echo "=== 1) KULLANICI SENARYOSU (grid AÇIK): ham 322 → ORTA durak 324 ==="
run_editor ../tests/test_v812_e2e_1_orta_gridacik.txt
check "button1.Y == 324 (ORTA — grid'e uymayan durak YAKALANDI; eski akış 320'de kalırdı)" \
  '[ "$(Yof /tmp/v812_1.imgod button1)" = "324" ]'
check "boyutlar kullanıcı senaryosuyla birebir: button1 104x24, button2 120x32" \
  'grep -q "button1:104x24" /tmp/v812_1_sizes.txt && grep -q "button2:120x32" /tmp/v812_1_sizes.txt'
check "snaplines: merkez hattı (Y,1) y≈336 — grid açıkken de ORTA çizgisi görünür" \
  'python3 -c "
import sys
L=[l.strip() for l in open(\"/tmp/v812_1.txt\") if l.strip() and l.strip()!=\"NONE\"]
ok=any(l.startswith(\"Y,1,\") and abs(float(l.split(\",\")[2])-336.0)<=0.6 for l in L)
sys.exit(0 if ok else 1)"'
check "görsel kanıt BMP alındı (/tmp/v812_1.bmp)" '[ -s /tmp/v812_1.bmp ]'

echo "=== 2) ORTA'dan yine aşağı → ALT (328) — grid açık ==="
run_editor ../tests/test_v812_e2e_2_alt_gridacik.txt
check "button1.Y == 328 (ALT durak)" '[ "$(Yof /tmp/v812_2.imgod button1)" = "328" ]'
check "snaplines: alt kenar (Y,2) y≈352" \
  'python3 -c "
import sys
L=[l.strip() for l in open(\"/tmp/v812_2.txt\") if l.strip() and l.strip()!=\"NONE\"]
ok=any(l.startswith(\"Y,2,\") and abs(float(l.split(\",\")[2])-352.0)<=0.6 for l in L)
sys.exit(0 if ok else 1)"'

echo "=== 3) TERS yön: sürüklenen 120x32, hedef 104x24 → ORTA 316 (grid dışı) ==="
run_editor ../tests/test_v812_e2e_3_ters_yon.txt
check "button1.Y == 316 (ORTA durak — hedef 24 px: 316 grid'e UYMAZ, snap aldı)" \
  '[ "$(Yof /tmp/v812_3.imgod button1)" = "316" ]'
check "boyutlar: button1 120x32 (sürüklenen), button2 104x24 (hedef)" \
  'grep -q "button1:120x32" /tmp/v812_3_sizes.txt && grep -q "button2:104x24" /tmp/v812_3_sizes.txt'
check "snaplines: merkez hattı (Y,1) y≈332" \
  'python3 -c "
import sys
L=[l.strip() for l in open(\"/tmp/v812_3.txt\") if l.strip() and l.strip()!=\"NONE\"]
ok=any(l.startswith(\"Y,1,\") and abs(float(l.split(\",\")[2])-332.0)<=0.6 for l in L)
sys.exit(0 if ok else 1)"'

echo "=== 4) Snap YOK iken ızgara KORUNUR (320 — 8'lik yuvarlama) ==="
run_editor ../tests/test_v812_e2e_4_snap_yok_grid.txt
check "button1.Y == 320 (ham 321 → grid 320; snap adayı yoktu)" \
  '[ "$(Yof /tmp/v812_4.imgod button1)" = "320" ]'
check "snaplines: çizgi YOK (NONE)" \
  '[ "$(cat /tmp/v812_4.txt)" = "NONE" ]'

echo ""
echo "SONUC: $PASS PASS, $FAIL FAIL"
exit $FAIL
