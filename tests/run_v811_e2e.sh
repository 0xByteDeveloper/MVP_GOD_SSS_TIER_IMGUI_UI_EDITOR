#!/bin/bash
# run_v811_e2e.sh — v8.11 SIRALI DURAK + Ctrl+Z/Y ODAK e2e (Wine + Xvfb)
# 1) ÜST→ORTA : 320'den +2 px aşağı  → ORTA (324) + merkez hattı (turuncu)
# 2) ORTA→ALT : 324'ten +2 px aşağı  → ALT (328) + alt kenar çizgisi
# 3) ALT→ORTA : 328'den -2 px yukarı → ORTA (324)  [2 ile AYNI ham konum,
#               TERS yön → TERS durak: beraberlikte yön kuralı kanıtı]
# 4) ORTA→ÜST : 324'ten -2 px yukarı → ÜST (320) + üst kenar çizgisi
# 5) ODAK     : sürükle → Ctrl+Z/Ctrl+Y → odak button1 (form DEĞİL)
# 6) ODAK     : form boyutu geri alımı → odak FORM (kullanıcı izni)
# 7) ODAK     : silme geri alımı → silinen DÖNER + odak ONDA
set -u
cd "$(dirname "$0")/.."
export WINEPREFIX=/tmp/my-project/work/.wine64
export DISPLAY=:97
WINE=/tmp/my-project/tools/bin/wine85
WSRV=/tmp/my-project/tools/bin/wineserver64
EXE=Bin/imgod_editor_x64.exe

pkill -f "Xvfb :97" 2>/dev/null; sleep 0.5
Xvfb :97 -screen 0 1680x960x24 > /tmp/xvfb_v811.log 2>&1 &
XPID=$!
trap 'kill $XPID 2>/dev/null' EXIT
sleep 1.5

run_editor() {   # <selftest>
    (cd Bin && rm -f state_*.imgod state_*.txt && timeout 100 "$WINE" ./imgod_editor_x64.exe --selftest "$1" > /tmp/wine_v811.log 2>&1)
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
Yof() {  # <imgod> <name> — Y değerini yaz
    python3 -c "import json;d=json.load(open('$1'));c=[x for x in d['Forms'][0]['Ctrls'] if x['Name']=='$2'][0];print(c['Y'])"
}
Xof() {
    python3 -c "import json;d=json.load(open('$1'));c=[x for x in d['Forms'][0]['Ctrls'] if x['Name']=='$2'][0];print(c['X'])"
}

echo "=== 1) ÜST hiza (320) + 2 px aşağı → ORTA durak (324) ==="
run_editor ../tests/test_v811_e2e_1_ust_orta.txt
check "button1.Y == 324 (ORTA — kullanıcı: 'üstten aşağı ORTA'ya otursun')" \
  '[ "$(Yof /tmp/v811_1.imgod button1)" = "324" ]'
check "button1.X == 240 (X kaymadı — yalnız dikey durak)" \
  '[ "$(Xof /tmp/v811_1.imgod button1)" = "240" ]'
check "snaplines: TEK çizgi — merkez hattı (Y,1) y≈336" \
  'python3 -c "
import sys
L=[l.strip() for l in open(\"/tmp/v811_1.txt\") if l.strip() and l.strip()!=\"NONE\"]
ok=len(L)==1 and L[0].startswith(\"Y,1,\") and abs(float(L[0].split(\",\")[2])-336.0)<=0.6
sys.exit(0 if ok else 1)"'
check "boyutlar kullanıcı senaryosuyla birebir: button1 120x24, button2 120x32" \
  'grep -q "button1:120x24" /tmp/v811_1_sizes.txt && grep -q "button2:120x32" /tmp/v811_1_sizes.txt'
check "görsel kanıt BMP alındı (/tmp/v811_1.bmp)" '[ -s /tmp/v811_1.bmp ]'

echo "=== 2) ORTA hiza (324) + 2 px aşağı → ALT durak (328) ==="
run_editor ../tests/test_v811_e2e_2_orta_alt.txt
check "button1.Y == 328 (ALT — 'yine aşağı indirirsem alt kenarı')" \
  '[ "$(Yof /tmp/v811_2.imgod button1)" = "328" ]'
check "snaplines: TEK çizgi — alt kenar (Y,2) y≈352" \
  'python3 -c "
import sys
L=[l.strip() for l in open(\"/tmp/v811_2.txt\") if l.strip() and l.strip()!=\"NONE\"]
ok=len(L)==1 and L[0].startswith(\"Y,2,\") and abs(float(L[0].split(\",\")[2])-352.0)<=0.6
sys.exit(0 if ok else 1)"'

echo "=== 3) ALT hiza (328) - 2 px yukarı → ORTA (324) — yön kanıtı ==="
run_editor ../tests/test_v811_e2e_3_alt_orta.txt
check "button1.Y == 324 (ayni ham konum 326, TERS yön → TERS durak)" \
  '[ "$(Yof /tmp/v811_3.imgod button1)" = "324" ]'
check "snaplines: TEK çizgi — merkez hattı (Y,1) y≈336" \
  'python3 -c "
import sys
L=[l.strip() for l in open(\"/tmp/v811_3.txt\") if l.strip() and l.strip()!=\"NONE\"]
ok=len(L)==1 and L[0].startswith(\"Y,1,\") and abs(float(L[0].split(\",\")[2])-336.0)<=0.6
sys.exit(0 if ok else 1)"'

echo "=== 4) ORTA hiza (324) - 2 px yukarı → ÜST durak (320) ==="
run_editor ../tests/test_v811_e2e_4_orta_ust.txt
check "button1.Y == 320 (sıranın sonu: üst kenar)" \
  '[ "$(Yof /tmp/v811_4.imgod button1)" = "320" ]'
check "snaplines: TEK çizgi — üst kenar (Y,0) y≈320" \
  'python3 -c "
import sys
L=[l.strip() for l in open(\"/tmp/v811_4.txt\") if l.strip() and l.strip()!=\"NONE\"]
ok=len(L)==1 and L[0].startswith(\"Y,0,\") and abs(float(L[0].split(\",\")[2])-320.0)<=0.6
sys.exit(0 if ok else 1)"'

echo "=== 5) ODAK — Ctrl+Z/Y sonrası son değişen nesne (button1) ==="
run_editor ../tests/test_v811_e2e_odak_nesne.txt
check "sürükleme sonrası odak: button1" '[ "$(cat /tmp/v811_odak_once.txt)" = "FOCUS:button1" ]'
check "Ctrl+Z sonrası odak: button1 (eski davranış FORM'du — şikâyet buydu)" \
  '[ "$(cat /tmp/v811_odak_geri.txt)" = "FOCUS:button1" ]'
check "Ctrl+Y sonrası odak: button1" '[ "$(cat /tmp/v811_odak_ileri.txt)" = "FOCUS:button1" ]'
check "geri alma konumu da döndü: sürükleme 100,80 → Ctrl+Z 40,40 → Ctrl+Y 100,80" \
  'python3 -c "
import json, sys
def p(f): 
    d=json.load(open(f)); c=[x for x in d[\"Forms\"][0][\"Ctrls\"] if x[\"Name\"]==\"button1\"][0]
    return (c[\"X\"],c[\"Y\"])
sys.exit(0 if p(\"/tmp/v811_odak_drag.imgod\")==(100,80) and p(\"/tmp/v811_odak_geri.imgod\")==(40,40) and p(\"/tmp/v811_odak_ileri.imgod\")==(100,80) else 1)"'

echo "=== 6) ODAK — formu değiştirdiysem geri alınca FORM odaklanır ==="
run_editor ../tests/test_v811_e2e_odak_form.txt
check "boyutlandırma sırasında odak: FORM" '[ "$(cat /tmp/v811_form_once.txt)" = "FOCUS:FORM" ]'
check "Ctrl+Z sonrası odak: FORM (formun kendisi değişmişti — kullanıcı izni)" \
  '[ "$(cat /tmp/v811_form_geri.txt)" = "FOCUS:FORM" ]'
check "form boyutu geri döndü (500x400)" \
  'python3 -c "
import json, sys
d=json.load(open(\"/tmp/v811_form.imgod\"))
f=d[\"Forms\"][0]
sys.exit(0 if f[\"FormW\"]==500 and f[\"FormH\"]==400 else 1)"'

echo "=== 7) ODAK — silinen nesne geri alınınca DÖNER ve odak ONDA ==="
run_editor ../tests/test_v811_e2e_odak_sil.txt
check "silme sonrası odak: FORM (seçim boşaldı)" '[ "$(cat /tmp/v811_sil_sonrasi.txt)" = "FOCUS:FORM" ]'
check "Ctrl+Z sonrası odak: button2 (silinen geri döndü VE odaklandı)" \
  '[ "$(cat /tmp/v811_sil_geri.txt)" = "FOCUS:button2" ]'
check "button2 gerçekten geri geldi (240,40)" \
  'python3 -c "
import json, sys
d=json.load(open(\"/tmp/v811_sil_geri.imgod\"))
c=[x for x in d[\"Forms\"][0][\"Ctrls\"] if x[\"Name\"]==\"button2\"]
sys.exit(0 if c and c[0][\"X\"]==240 and c[0][\"Y\"]==40 else 1)"'

echo ""
echo "SONUC: $PASS PASS, $FAIL FAIL"
exit $FAIL
