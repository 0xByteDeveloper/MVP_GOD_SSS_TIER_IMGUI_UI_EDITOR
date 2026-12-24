#!/bin/bash
# run_v82_only.sh — yalnız v8.2 Derleme Merkezi e2e testleri (hızlı tur)
set -u
cd /home/z/my-project/work/god_editor
export WINEPREFIX=/home/z/my-project/work/.wine64
export DISPLAY=:97
WINE=/home/z/my-project/tools/bin/wine64
PASS=0; FAIL=0; FAILED=()

pkill -f "Xvfb :97" 2>/dev/null; sleep 0.5
Xvfb :97 -screen 0 1680x960x24 > /tmp/xvfb_v82.log 2>&1 &
XPID=$!
trap 'kill $XPID 2>/dev/null' EXIT
sleep 1.5

check() {
    if eval "$2" >/dev/null 2>&1; then echo "  [PASS] $1"; PASS=$((PASS+1))
    else echo "  [FAIL] $1"; FAIL=$((FAIL+1)); FAILED+=("$1"); fi
}

echo "=== v8.2 DERLEME MERKEZİ e2e (sahte MSBuild) ==="
rm -f Bin/v82_*.txt Bin/v82_panel.bmp
rm -rf Bin/V7Projeler/V82Denem Bin/V7Projeler/V82Fail
( cd /home/z/my-project/work/god_editor/Bin && rm -f state_v82*.imgod state_v82*.txt && \
  IMOD_FAKE_MSBUILD=fakebuild.cmd timeout 300 "$WINE" ./imgod_editor_x64.exe --selftest ../tests/test_v82_build.txt > /tmp/wine_v82.log 2>&1 ) &
V82PID=$!
sleep 200
kill $V82PID 2>/dev/null; sleep 0.7
timeout 12 "$WINE" -k >/dev/null 2>&1
timeout 12 /home/z/my-project/tools/bin/wineserver64 -k >/dev/null 2>&1
pkill -9 -f imgod_editor_x64 >/dev/null 2>&1
sleep 0.5
cd /home/z/my-project/work/god_editor

V82P=Bin/V7Projeler/V82Denem
check "DERLE (tek): 1 iş, 1 OK" 'grep -q "total=1 ok=1" Bin/v82_one.txt'
check "DERLE (tek): exit=0 + çıktı yolu" 'grep -q "exit=0" Bin/v82_one.txt && grep -q "V82Denem.exe" Bin/v82_one.txt'
check "DERLE (tek): çıktı DOSYASI yaratıldı (x64\\Release)" '[ -f "$V82P/x64/Release/V82Denem.exe" ]'
check "DERLE (tek): build_logs + komut" 'ls "$V82P/build_logs/"*.log >/dev/null 2>&1 && grep -l "fakebuild" "$V82P/build_logs/"*.log >/dev/null 2>&1'
check "TOPLU: 4 iş 4 OK" 'grep -q "total=4 ok=4" Bin/v82_toplu.txt'
check "TOPLU: 4 kombinasyon" 'grep -q "x64.*Release" Bin/v82_toplu.txt && grep -q "x64.*Debug" Bin/v82_toplu.txt && grep -q "x86.*Release" Bin/v82_toplu.txt && grep -q "x86.*Debug" Bin/v82_toplu.txt'
check "TOPLU: x86 çıktıları (Release/, Debug/)" '[ -f "$V82P/Release/V82Denem.exe" ] && [ -f "$V82P/Debug/V82Denem.exe" ]'
check "MEGA (EXE): 20 iş 20 OK" 'grep -q "total=20 ok=20" Bin/v82_mega.txt'
check "MEGA: 5 DX etiketi" 'grep -q "Dx11" Bin/v82_mega.txt && grep -q "Dx9" Bin/v82_mega.txt && grep -q "Dx10" Bin/v82_mega.txt && grep -q "Dx12" Bin/v82_mega.txt && grep -q "OpenGL3" Bin/v82_mega.txt'
check "MEGA: DX geçişleri GERÇEKTEN dosyalara işlendi (her DX'in vcxproj logu)" 'grep -l "imgui_impl_dx9.cpp" "$V82P/build_logs/"build_dx9*.log >/dev/null 2>&1 && grep -l "imgui_impl_dx10.cpp" "$V82P/build_logs/"build_dx10*.log >/dev/null 2>&1 && grep -l "imgui_impl_dx12.cpp" "$V82P/build_logs/"build_dx12*.log >/dev/null 2>&1 && grep -l "imgui_impl_opengl3.cpp" "$V82P/build_logs/"build_opengl3*.log >/dev/null 2>&1'
check "MEGA: 20 derleme logu üretildi" '[ $(ls "$V82P/build_logs/"*.log | wc -l) -ge 20 ]'
check "MEGA: bitince kullanıcının DX'ine DÖNDÜ (backend=dx11)" 'grep -q "backend=dx11" Bin/v82_mega.txt'
check "MEGA (DLL): 4 işe İNDİ (DX sabit — DLL hep DX11)" 'grep -q "total=4 ok=4" Bin/v82_megadll.txt'
check "MEGA (DLL): .dll çıktısı arandı" 'grep -q "V82Denem.dll" Bin/v82_megadll.txt'
check "İPTAL: kuyruk yarıda kesildi (CANCEL işaretli, tamamlanmadı)" 'grep -q "total=20" Bin/v82_cancel.txt && grep -q "CANCEL" Bin/v82_cancel.txt && ! grep -q "ok=20" Bin/v82_cancel.txt'
check "panel ekran görüntüsü alındı (v82_panel.bmp)" '[ -s Bin/v82_panel.bmp ]'

echo "=== v8.2 başarısız derleme (fakefail.cmd) ==="
( cd /home/z/my-project/work/god_editor/Bin && \
  IMOD_FAKE_MSBUILD=fakefail.cmd timeout 120 "$WINE" ./imgod_editor_x64.exe --selftest ../tests/test_v82_fail.txt > /tmp/wine_v82f.log 2>&1 ) &
V82FPID=$!
sleep 60
kill $V82FPID 2>/dev/null; sleep 0.7
timeout 12 "$WINE" -k >/dev/null 2>&1
timeout 12 /home/z/my-project/tools/bin/wineserver64 -k >/dev/null 2>&1
pkill -9 -f imgod_editor_x64 >/dev/null 2>&1
sleep 0.5
cd /home/z/my-project/work/god_editor

check "HATA: 0 OK 1 FAIL" 'grep -q "total=1 ok=0" Bin/v82_fail.txt'
check "HATA: exit=1 + err=1" 'grep -q "exit=1" Bin/v82_fail.txt && grep -q "err=1" Bin/v82_fail.txt'
check "HATA: çıktı yok" '[ ! -f Bin/V7Projeler/V82Fail/x64/Release/V82Fail.exe ]'
check "HATA: log'da error C2065" 'grep -l "error C2065" Bin/V7Projeler/V82Fail/build_logs/*.log >/dev/null 2>&1'

echo ""
echo "SONUÇ: $PASS PASS / $FAIL FAIL"
[ $FAIL -gt 0 ] && printf 'BAŞARISIZ: %s\n' "${FAILED[*]}" && exit 1
echo "v8.2 E2E TÜM TESTLER GEÇTİ"
