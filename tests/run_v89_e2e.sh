#!/bin/bash
# run_v89_e2e.sh — v8.9 snapline YÖN KURALI e2e (Wine + Xvfb; v8.11'e uyarlandı)
# 1) v8.8 regresyonu: sağa sürükle → SOL kenar hizası (button1.x == 240)
# 2) v8.9 YUKARI: durak y=61 (üst -1 tek yakın) → ÜST kenar → button1.y == 60
# 3) v8.9 AŞAĞI: durak y=66 (alt 0 tam hizada) → ALT kenar → button1.y == 66
# v8.11 NOT: yön artık beraberlikleri çözüyor; duraklar beraberlik DIŞINDA
# bittiği için üst/alt eşitliği aynı şekilde kanıtlanıyor (60/66).
set -u
cd "$(dirname "$0")/.."
export WINEPREFIX=/tmp/my-project/work/.wine64
export DISPLAY=:97
WINE=/tmp/my-project/tools/bin/wine85
WSRV=/tmp/my-project/tools/bin/wineserver64
EXE=Bin/imgod_editor_x64.exe

pkill -f "Xvfb :97" 2>/dev/null; sleep 0.5
Xvfb :97 -screen 0 1680x960x24 > /tmp/xvfb_v89.log 2>&1 &
XPID=$!
trap 'kill $XPID 2>/dev/null' EXIT
sleep 1.5

run_editor() {   # <selftest> <saniye>
    (cd Bin && rm -f state_*.imgod state_*.txt && timeout 100 "$WINE" ./imgod_editor_x64.exe --selftest "$1" > /tmp/wine_v89.log 2>&1)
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

echo "=== 1) v8.8 REGRESYON: sağa sürükle → sol kenar hizası ==="
run_editor ../tests/test_v88_e2e_b.txt 15
check "button1.x == 240 (button2 solu; v8.8 düşüşü korundu)" \
  'python3 -c "import json;d=json.load(open(\"/tmp/v88_snap.imgod\"));c=[x for x in d[\"Forms\"][0][\"Ctrls\"] if x[\"Name\"]==\"button1\"][0];exit(0 if c[\"X\"]==240 else 1)"'

echo "=== 2) v8.9 YUKARI: durak y=61 → ÜST kenara (y=60) ==="
run_editor ../tests/test_v89_e2e_yukari.txt 15
check "button1.y == 60 (button2 ÜST kenarıyla hizalı)" \
  'python3 -c "import json;d=json.load(open(\"/tmp/v89_up.imgod\"));c=[x for x in d[\"Forms\"][0][\"Ctrls\"] if x[\"Name\"]==\"button1\"][0];exit(0 if c[\"Y\"]==60 else 1)"'

echo "=== 3) v8.9 AŞAĞI: durak y=66 → ALT kenara (y=66) ==="
run_editor ../tests/test_v89_e2e_asagi.txt 15
check "button1.y == 66 (button1 alt = 94 = button2 ALT kenarı)" \
  'python3 -c "import json;d=json.load(open(\"/tmp/v89_down.imgod\"));c=[x for x in d[\"Forms\"][0][\"Ctrls\"] if x[\"Name\"]==\"button1\"][0];exit(0 if c[\"Y\"]==66 else 1)"'

echo "=== 4) EŞİTLİK KANITI: yukarı → üst, aşağı → alt ==="
check "yukarı(60) != aşağı(66) — yön kenarı belirler" \
  'python3 -c "
import json
u=json.load(open(\"/tmp/v89_up.imgod\"));d=json.load(open(\"/tmp/v89_down.imgod\"))
cu=[x for x in u[\"Forms\"][0][\"Ctrls\"] if x[\"Name\"]==\"button1\"][0]
cd=[x for x in d[\"Forms\"][0][\"Ctrls\"] if x[\"Name\"]==\"button1\"][0]
exit(0 if (cu[\"Y\"]==60 and cd[\"Y\"]==66) else 1)"'

echo "=== 5) görsel kanıt BMP'leri ==="
check "yukarı sürükleme ortası görüntüsü alındı (/tmp/v89_up.bmp)" '[ -s /tmp/v89_up.bmp ]'
check "aşağı sürükleme ortası görüntüsü alındı (/tmp/v89_down.bmp)" '[ -s /tmp/v89_down.bmp ]'

echo ""
echo "SONUC: $PASS PASS, $FAIL FAIL"
exit $FAIL
