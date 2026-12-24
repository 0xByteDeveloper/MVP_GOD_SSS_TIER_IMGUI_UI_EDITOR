#!/bin/bash
# run_v813_e2e.sh — v8.13 BOYUTLANDIRMA HİZALAMASI e2e (Wine + Xvfb, grid AÇIK)
# Kullanıcı: "nesneyi büyütürken/küçültürken de hizalayabileyim — yan yana 2
# buton, alt kenardan büyütürken yanındaki butonun hizasına hizalanabilsin;
# yalnız alt değil TÜM kenar/köşelerde olsun."
# 1) KULLANICI: alt tutamak +6 → komşu ALT hattı 352 (Height 32) + kılavuz
# 2) GRID DIŞI: hedef alt 350 → Height 30 (eski akış 32 verirdi — kanıt)
# 3) SAĞ KENAR: +25 → komşunun SOL hattına bitişik (Width 129; grid 128)
# 4) REGRESYON: snap yok → ızgara yuvarlaması korunur (Height 48)
set -u
cd "$(dirname "$0")/.."
export WINEPREFIX=/tmp/my-project/work/.wine64
export DISPLAY=:97
WINE=/tmp/my-project/tools/bin/wine85
WSRV=/tmp/my-project/tools/bin/wineserver64
EXE=Bin/imgod_editor_x64.exe

pkill -f "Xvfb :97" 2>/dev/null; sleep 0.5
Xvfb :97 -screen 0 1680x960x24 > /tmp/xvfb_v813.log 2>&1 &
XPID=$!
trap 'kill $XPID 2>/dev/null' EXIT
sleep 1.5

run_editor() {   # <selftest>
    (cd Bin && rm -f state_*.imgod state_*.txt && timeout 100 "$WINE" ./imgod_editor_x64.exe --selftest "$1" > /tmp/wine_v813.log 2>&1)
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
Hof() {  # <imgod> <name> — Height (imgod JSON üst düzey 'H' alanı)
    python3 -c "import json;d=json.load(open('$1'));c=[x for x in d['Forms'][0]['Ctrls'] if x['Name']=='$2'][0];print(c['H'])"
}
Wof() {
    python3 -c "import json;d=json.load(open('$1'));c=[x for x in d['Forms'][0]['Ctrls'] if x['Name']=='$2'][0];print(c['W'])"
}

echo "=== 1) KULLANICI SENARYOSU: alt tutamak +6 → komşu ALT hattı (352) ==="
run_editor ../tests/test_v813_e2e_1_kullanici_alt.txt
check "button1.Height == 32 (alt kenar 352'ye yapıştı; grid'li sürüklemede snap kazandı)" \
  '[ "$(Hof /tmp/v813_1.imgod button1)" = "32" ]'
check "button1.Y hâlâ 320 (SABİT kenar itilmedi)" \
  '[ "$(python3 -c "import json;d=json.load(open(\"/tmp/v813_1.imgod\"));c=[x for x in d[\"Forms\"][0][\"Ctrls\"] if x[\"Name\"]==\"button1\"][0];print(c[\"Y\"])" )" = "320" ]'
check "snaplines: alt kenar hattı (Y,2) y≈352 göründü" \
  'python3 -c "
import sys
L=[l.strip() for l in open(\"/tmp/v813_1.txt\") if l.strip() and l.strip()!=\"NONE\"]
ok=any(l.startswith(\"Y,2,\") and abs(float(l.split(\",\")[2])-352.0)<=0.6 for l in L)
sys.exit(0 if ok else 1)"'
check "gerçek çizim boyutu da 104x32 (WYSIWYG: objsize)" \
  'grep -q "button1:104x32" /tmp/v813_1_sizes.txt'

echo "=== 2) GRID'E UYMAYAN hat: hedef alt 350 → Height 30 ==="
run_editor ../tests/test_v813_e2e_2_griddisi_alt.txt
check "button1.Height == 30 (ham 348 → 350; ESKİ akış grid(28)=32 → 352 verirdi)" \
  '[ "$(Hof /tmp/v813_2.imgod button1)" = "30" ]'
check "snaplines: alt kenar (Y,2) y≈350" \
  'python3 -c "
import sys
L=[l.strip() for l in open(\"/tmp/v813_2.txt\") if l.strip() and l.strip()!=\"NONE\"]
ok=any(l.startswith(\"Y,2,\") and abs(float(l.split(\",\")[2])-350.0)<=0.6 for l in L)
sys.exit(0 if ok else 1)"'

echo "=== 3) SAĞ kenar → komşunun SOL hattına bitişik (Width 129) ==="
run_editor ../tests/test_v813_e2e_3_sag_bitisik.txt
check "button1.Width == 129 (sağ kenar 369'a yapıştı; grid 128 verirdi)" \
  '[ "$(Wof /tmp/v813_3.imgod button1)" = "129" ]'
check "button1.Height == 24 (dikey eksen dokunulmadı)" \
  '[ "$(Hof /tmp/v813_3.imgod button1)" = "24" ]'
check "snaplines: sol kenar hattı (X,0) x≈369" \
  'python3 -c "
import sys
L=[l.strip() for l in open(\"/tmp/v813_3.txt\") if l.strip() and l.strip()!=\"NONE\"]
ok=any(l.startswith(\"X,0,\") and abs(float(l.split(\",\")[2])-369.0)<=0.6 for l in L)
sys.exit(0 if ok else 1)"'

echo "=== 4) REGRESYON: snap YOK iken ızgara korunur (Height 48) ==="
run_editor ../tests/test_v813_e2e_4_snap_yok_grid.txt
check "button1.Height == 48 (ham 365 → grid 368; 8'lik yuvarlama AYNEN)" \
  '[ "$(Hof /tmp/v813_4.imgod button1)" = "48" ]'
check "snaplines: çizgi YOK (NONE)" '[ "$(cat /tmp/v813_4.txt)" = "NONE" ]'

echo ""
echo "SONUC: $PASS PASS, $FAIL FAIL"
exit $FAIL
