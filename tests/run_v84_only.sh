#!/bin/bash
# run_v84_only.sh — v8.4 MEGA KLASÖR YAPISI e2e testi (Wine + Xvfb + sahte MSBuild)
# Kullanım: bash tests/run_v84_only.sh
# Doğrular:
#   1) DLL mega = 20 iş (dx8..dx12 × Release/Debug × x86/x64) — küçülme YOK
#   2) ÇIKTI DOSYALARI kullanıcı tanımındaki klasörlerde: Release\dx8\Ad.dll ...
#      Debug\dx12\Ad.dll (x86 ana klasör; x64 \x64 altında)
#   3) -p:OutDir komut satırında (çift tersbölü kaçışıyla)
#   4) her DX grubunda proje O DX ile yeniden üretildi (vcxproj logları)
#   5) mega bitince kullanıcının DX'ine dönüş
set -u
cd /home/z/my-project/work/god_editor
export WINEPREFIX=/tmp/my-project/work/.wine64
export DISPLAY=:97
WINE=/tmp/my-project/tools/bin/wine85
WSRV=/tmp/my-project/tools/bin/wineserver64

pkill -f "Xvfb :97" 2>/dev/null; sleep 0.5
Xvfb :97 -screen 0 1680x960x24 > /tmp/xvfb_v84.log 2>&1 &
XPID=$!
trap 'kill $XPID 2>/dev/null' EXIT
sleep 1.5

rm -f Bin/v84_megadll.txt Bin/state_v84*.imgod Bin/state_v84*.txt
rm -rf Bin/V7Projeler/V84Mega

( cd /home/z/my-project/work/god_editor/Bin && \
  IMOD_FAKE_MSBUILD=fakebuild.cmd timeout 400 "$WINE" ./imgod_editor_x64.exe --selftest ../tests/test_v84_mega.txt > /tmp/wine_v84.log 2>&1 ) &
TPID=$!
sleep 300
kill $TPID 2>/dev/null; sleep 0.7
timeout 12 "$WINE" -k >/dev/null 2>&1
timeout 12 "$WSRV" -k >/dev/null 2>&1
pkill -9 -f imgod_editor_x64 >/dev/null 2>&1
sleep 0.5

PASS=0; FAIL=0; FAILED=()
check() {
    if eval "$2" >/dev/null 2>&1; then echo "  [PASS] $1"; PASS=$((PASS+1))
    else echo "  [FAIL] $1"; FAIL=$((FAIL+1)); FAILED+=("$1"); fi
}

P=Bin/V7Projeler/V84Mega
echo "=== v8.4 MEGA klasör yapısı (DLL) ==="
check "DLL mega: 20 iş 20 OK (küçülme YOK)" 'grep -q "total=20 ok=20" Bin/v84_megadll.txt'
check "DLL mega: Dx8..Dx12 etiketleri" 'grep -q "Dx8" Bin/v84_megadll.txt && grep -q "Dx9" Bin/v84_megadll.txt && grep -q "Dx10" Bin/v84_megadll.txt && grep -q "Dx11" Bin/v84_megadll.txt && grep -q "Dx12" Bin/v84_megadll.txt'
check "sıra: Release bloğu Debug'dan ÖNCE" 'python3 -c "
import sys
sat=[l for l in open(\"Bin/v84_megadll.txt\") if \"\\t\" in l]
rel=[i for i,l in enumerate(sat) if \"Release\" in l]; dbg=[i for i,l in enumerate(sat) if \"Debug\" in l]
sys.exit(0 if rel and dbg and max(rel)<min(dbg) else 1)"'

echo "--- kullanıcı tanımındaki yollar (x86 = ana klasör) ---"
for dx in dx8 dx9 dx10 dx11 dx12; do
    check "Release\\$dx\\V84Mega.dll (x86)" "[ -f '$P/Release/$dx/V84Mega.dll' ]"
done
for dx in dx8 dx9 dx10 dx11 dx12; do
    check "Debug\\$dx\\V84Mega.dll (x86)" "[ -f '$P/Debug/$dx/V84Mega.dll' ]"
done
echo "--- x64 alt klasörleri (çakışma yok) ---"
for dx in dx8 dx9 dx10 dx11 dx12; do
    check "Release\\$dx\\x64\\V84Mega.dll" "[ -f '$P/Release/$dx/x64/V84Mega.dll' ]"
done
check "Debug\\dx12\\x64\\V84Mega.dll (son iş)" "[ -f '$P/Debug/dx12/x64/V84Mega.dll' ]"
check "toplam 20 DLL dosyası" '[ "$(find "$P/Release" "$P/Debug" -name V84Mega.dll 2>/dev/null | wc -l)" = "20" ]'

echo "--- komut satırı + DX geçişleri ---"
check "log: -p:OutDir geçti (çift tersbölü kaçışı)" 'grep -l -- "-p:OutDir=" "$P/build_logs/"*.log >/dev/null 2>&1'
check "log: dx8 OutDir yolu doğru" 'grep -l -- "Release\\\\dx8\\\\\\\\" "$P/build_logs/"build_dx8*.log >/dev/null 2>&1'
check "dx8: backend cpp YOK (yalnız win32 — özel çizer dllmain'de)" '! grep -q "imgui_impl_dx[0-9]" "$P/build_logs/"build_dx8*.log'
check "dx9 grubu: imgui_impl_dx9.cpp üretildi" 'grep -l "imgui_impl_dx9.cpp" "$P/build_logs/"build_dx9*.log >/dev/null 2>&1'
check "dx10 grubu: imgui_impl_dx10.cpp üretildi" 'grep -l "imgui_impl_dx10.cpp" "$P/build_logs/"build_dx10*.log >/dev/null 2>&1'
check "dx12 grubu: imgui_impl_dx12.cpp üretildi" 'grep -l "imgui_impl_dx12.cpp" "$P/build_logs/"build_dx12*.log >/dev/null 2>&1'
check "20 derleme logu" '[ "$(ls "$P/build_logs/"*.log | wc -l)" -ge 20 ]'
check "mega bitince kullanıcının DX'ine DÖNDÜ (backend=dx11)" 'grep -q "backend=dx11" Bin/v84_megadll.txt'

echo ""
echo "SONUÇ: $PASS PASS / $FAIL FAIL"
[ $FAIL -gt 0 ] && printf 'BAŞARISIZ: %s\n' "${FAILED[*]}" && exit 1
echo "v8.4 MEGA KLASÖR TESTLERİ GEÇTİ"
