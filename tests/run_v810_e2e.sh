#!/bin/bash
# run_v810_e2e.sh — v8.10 ÇOKLU KILAVUZ + ORTAYA HİZASI e2e (Wine + Xvfb)
# 1) EŞ BOYUT YAN YANA: üst+alt çizgilerin İKİSİ de görünür (üst üste binme yok)
# 2) EŞ BOYUT ALT ÜSTE: sol+sağ çizgilerin İKİSİ de görünür (2 çizgi)
# 3) ORTAYA HİZASI: label yazısı ↔ button yazısı merkez hattında (tek turuncu)
# 4) v8.9 REGRESYON: aynı konum, ters yön → ters kenar (yön kuralı korunur)
set -u
cd "$(dirname "$0")/.."
export WINEPREFIX=/tmp/my-project/work/.wine64
export DISPLAY=:97
WINE=/tmp/my-project/tools/bin/wine85
WSRV=/tmp/my-project/tools/bin/wineserver64
EXE=Bin/imgod_editor_x64.exe

pkill -f "Xvfb :97" 2>/dev/null; sleep 0.5
Xvfb :97 -screen 0 1680x960x24 > /tmp/xvfb_v810.log 2>&1 &
XPID=$!
trap 'kill $XPID 2>/dev/null' EXIT
sleep 1.5

run_editor() {   # <selftest>
    (cd Bin && rm -f state_*.imgod state_*.txt && timeout 100 "$WINE" ./imgod_editor_x64.exe --selftest "$1" > /tmp/wine_v810.log 2>&1)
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

echo "=== 1) EŞ BOYUT YAN YANA — üst+alt çizgilerin İKİSİ (üst üste binme YOK) ==="
run_editor ../tests/test_v810_e2e_esay.txt
check "button1.y == 60 (üst kenar hizası — yön kuralı yukarı→üst)" \
  'python3 -c "import json;d=json.load(open(\"/tmp/v810_esay.imgod\"));c=[x for x in d[\"Forms\"][0][\"Ctrls\"] if x[\"Name\"]==\"button1\"][0];exit(0 if c[\"Y\"]==60 else 1)"'
check "button1.x == 100 (X yapışması YOK — yan yana kalır)" \
  'python3 -c "import json;d=json.load(open(\"/tmp/v810_esay.imgod\"));c=[x for x in d[\"Forms\"][0][\"Ctrls\"] if x[\"Name\"]==\"button1\"][0];exit(0 if c[\"X\"]==100 else 1)"'
check "snaplines: TAM 2 yatay çizgi — üst (Y,0 y=60) VE alt (Y,2 y=94)" \
  'python3 -c "
import sys
L=[l.strip().split(\",\") for l in open(\"/tmp/v810_esay.txt\") if l.strip() and l.strip()!=\"NONE\"]
s=set((r[0],int(r[1]),round(float(r[2]))) for r in L)
want={(\"Y\",0,60),(\"Y\",2,94)}
sys.exit(0 if len(L)==2 and s==want else 1)"'
check "görsel kanıt BMP alındı (/tmp/v810_esay.bmp)" '[ -s /tmp/v810_esay.bmp ]'

echo "=== 2) EŞ BOYUT ALT ÜSTE — sol+sağ çizgilerin İKİSİ ==="
run_editor ../tests/test_v810_e2e_dikey.txt
check "button1.x == 80 (button2 soluyla hizalı)" \
  'python3 -c "import json;d=json.load(open(\"/tmp/v810_dikey.imgod\"));c=[x for x in d[\"Forms\"][0][\"Ctrls\"] if x[\"Name\"]==\"button1\"][0];exit(0 if c[\"X\"]==80 else 1)"'
check "snaplines: TAM 2 çizgi — X:0 (x=80) ve X:2 (x=200)" \
  'python3 -c "
import sys
L=[l.strip().split(\",\") for l in open(\"/tmp/v810_dikey.txt\") if l.strip() and l.strip()!=\"NONE\"]
s=set((r[0],int(r[1]),round(float(r[2]))) for r in L)
want={(\"X\",0,80),(\"X\",2,200)}
sys.exit(0 if len(L)==2 and s==want else 1)"'
check "görsel kanıt BMP alındı (/tmp/v810_dikey.bmp)" '[ -s /tmp/v810_dikey.bmp ]'

echo "=== 3) ORTAYA HİZASI — label yazısı ↔ button yazısı aynı hatta ==="
run_editor ../tests/test_v810_e2e_merkez.txt
check "text1.y == 69 (merkez 76.5 ≈ button merkezi 77 — yarım px)" \
  'python3 -c "import json;d=json.load(open(\"/tmp/v810_merkez.imgod\"));c=[x for x in d[\"Forms\"][0][\"Ctrls\"] if x[\"Name\"]==\"text1\"][0];exit(0 if c[\"Y\"]==69 else 1)"'
check "snaplines: TEK çizgi — merkez hattı (Y,1) y≈77" \
  'python3 -c "
import sys
L=[l.strip().split(\",\") for l in open(\"/tmp/v810_merkez.txt\") if l.strip() and l.strip()!=\"NONE\"]
ok=len(L)==1 and L[0][0]==\"Y\" and int(L[0][1])==1 and abs(float(L[0][2])-77.0)<=0.6
sys.exit(0 if ok else 1)"'
check "görsel kanıt BMP alındı (/tmp/v810_merkez.bmp)" '[ -s /tmp/v810_merkez.bmp ]'

echo "=== 4) v8.9/v8.11 REGRESYON — üst/alt eşitliği (duraklar beraberlik dışı) ==="
run_editor ../tests/test_v89_e2e_yukari.txt
Y1=$(python3 -c "import json;d=json.load(open(\"/tmp/v89_up.imgod\"));c=[x for x in d[\"Forms\"][0][\"Ctrls\"] if x[\"Name\"]==\"button1\"][0];print(c[\"Y\"])" 2>/dev/null)
run_editor ../tests/test_v89_e2e_asagi.txt
Y2=$(python3 -c "import json;d=json.load(open(\"/tmp/v89_down.imgod\"));c=[x for x in d[\"Forms\"][0][\"Ctrls\"] if x[\"Name\"]==\"button1\"][0];print(c[\"Y\"])" 2>/dev/null)
check "yukarı → üst kenar (y=60), aşağı → alt kenar (y=66) — eşitlik SÜRÜYOR" \
  '[ "$Y1" = "60" ] && [ "$Y2" = "66" ]'

echo ""
echo "SONUC: $PASS PASS, $FAIL FAIL"
exit $FAIL
