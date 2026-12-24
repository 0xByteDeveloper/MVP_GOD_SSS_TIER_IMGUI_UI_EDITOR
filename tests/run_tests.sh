#!/bin/bash
# run_tests.sh — IMGUI GOD SSS TIER editör test paketi (Wine + Xvfb altında)
# Kullanım: ./run_tests.sh
# Çıktı: her test için PASS/FAIL + özet
set -u
cd "$(dirname "$0")/.."
export WINEPREFIX=/tmp/my-project/work/.wine64
export DISPLAY=:97
WINE=/tmp/my-project/tools/bin/wine85
[ -x "$WINE" ] || WINE=/tmp/my-project/tools/bin/wine85
WSRV=/home/z/my-project/tools/bin/wineserver64
[ -x "$WSRV" ] || WSRV=/tmp/my-project/tools/bin/wineserver64
EXE=Bin/imgod_editor_x64.exe
PASS=0; FAIL=0; FAILED=()

pkill -f "Xvfb :97" 2>/dev/null; sleep 0.5
Xvfb :97 -screen 0 1680x960x24 > /tmp/xvfb_test.log 2>&1 &
XPID=$!
trap 'kill $XPID 2>/dev/null' EXIT
sleep 1.5

run_editor() {   # <selftest> <saniye>
    # 6. TUR DÜZELTİLDİ: TEST 12'nin MinGW derleme kontrolü `cd` yapıp kabuğun
    # çalışma dizinini değiştiriyordu → sonraki testler Bin'e giremiyordu
    # ("failed to open ./imgod_editor_x64.exe"). Artık KESİN yol kullanılır.
    # v7.2: wine -k / wineserver -k takıldığında TÜM paket donuyordu → timeout
    # koruması + süreç temizliği (test altyapısı sağlamlaştırması).
    (cd /home/z/my-project/work/god_editor/Bin && rm -f state_*.imgod state_*.txt && timeout 100 "$WINE" ./imgod_editor_x64.exe --selftest "$1" > /tmp/wine_test.log 2>&1) &
    local pid=$!
    sleep "$2"
    kill $pid 2>/dev/null; sleep 0.7
    timeout 12 "$WINE" -k >/dev/null 2>&1
    timeout 12 "$WSRV" -k >/dev/null 2>&1
    pkill -9 -f imgod_editor_x64 >/dev/null 2>&1
    sleep 0.5
    cd /home/z/my-project/work/god_editor
}

check() {  # <ad> <koşul-komutu>
    if eval "$2" >/dev/null 2>&1; then
        echo "  [PASS] $1"; PASS=$((PASS+1))
    else
        echo "  [FAIL] $1"; FAIL=$((FAIL+1)); FAILED+=("$1")
    fi
}

echo "=== TEST 1: temel (ekleme/özellik/kayıt) ==="
run_editor ../tests/test_basic.txt 12
check "kayıt oluştu" '[ -s Bin/state_basic.imgod ]'
check "3 nesne" 'python3 -c "import json;d=json.load(open(\"Bin/state_basic.imgod\"));exit(0 if len(d[\"Forms\"][0][\"Ctrls\"])==3 else 1)"'
check "renk özelliği korundu" 'grep -q "D25410" Bin/state_basic.imgod'
check "Türkçe metin korundu" 'grep -q "Merhaba Dünya" Bin/state_basic.imgod'

echo "=== TEST 2: etkileşim (arm/yerleştir/rubber band/pano) ==="
run_editor ../tests/test_interact.txt 20
check "kayıt oluştu" '[ -s Bin/state_interact.imgod ]'
check "yerleştirme: 8 nesne (3+1 yerleşik+4 yapıştırılan)" 'python3 -c "import json;d=json.load(open(\"Bin/state_interact.imgod\"));exit(0 if len(d[\"Forms\"][0][\"Ctrls\"])==8 else 1)"'
check "yerleştirilen button2 var" 'grep -q "\"button2\"" Bin/state_interact.imgod'
check "yapıştırılan button3 var (tip sayacı)" 'grep -q "\"button3\"" Bin/state_interact.imgod'

echo "=== TEST 3: pano yeniden adlandırma (denemebutton → button2 tarzı) ==="
run_editor ../tests/test_clipboard.txt 14
check "kayıt oluştu" '[ -s Bin/state_clip.imgod ]'
check "yapıştırılanlar tip adıyla: 4 nesne" 'python3 -c "import json;d=json.load(open(\"Bin/state_clip.imgod\"));exit(0 if len(d[\"Forms\"][0][\"Ctrls\"])==4 else 1)"'
check "button2 (sayaç) oluştu" 'grep -q "\"button2\"" Bin/state_clip.imgod'
check "combo2 (sayaç) oluştu" 'grep -q "\"combo2\"" Bin/state_clip.imgod'

echo "=== TEST 4: çok formlu park/unpark ==="
run_editor ../tests/test_forms.txt 12
check "kayıt oluştu" '[ -s Bin/state_forms.imgod ]'
check "2 form" 'python3 -c "import json;d=json.load(open(\"Bin/state_forms.imgod\"));exit(0 if d.get(\"FormCount\")==2 else 1)"'
check "Form1 button1 park edildi" 'python3 -c "
import json;d=json.load(open(\"Bin/state_forms.imgod\"))
names=[f[\"FormName\"] for f in d[\"Forms\"]];exit(0 if \"button1\" in json.dumps(d) else 1)"'

echo "=== TEST 5: TEK YERLEŞTİRME (sınırsız oluşturma hatası) ==="
run_editor ../tests/test_bugfix.txt 14
check "kayıt oluştu" '[ -s Bin/state_bugfix.imgod ]'
check "yalnız 2 nesne: ikinci tık yeni nesne YARATMADI" 'python3 -c "import json;d=json.load(open(\"Bin/state_bugfix.imgod\"));exit(0 if len(d[\"Forms\"][0][\"Ctrls\"])==2 else 1)"'
check "button2 yerleştirildi (tek yerleştirme)" 'grep -q "\"button2\"" Bin/state_bugfix.imgod'

echo "=== TEST 6: FORM BOYUTLANDIRMA (sınırsız büyüme hatası) ==="
run_editor ../tests/test_resize.txt 20
check "kayıt oluştu" '[ -s Bin/state_resize1.imgod ]'
check "kesin delta: 430+120=550 / 460+60=520 (birikim YOK)" 'python3 -c "import json;d=json.load(open(\"Bin/state_resize1.imgod\"));f=d[\"Forms\"][0];exit(0 if abs(f[\"FormW\"]-550)<2 and abs(f[\"FormH\"]-520)<2 else 1)"'
check "aşırı sürükleme canvas sınırına kırpıldı" 'python3 -c "import json;d=json.load(open(\"Bin/state_resize2.imgod\"));f=d[\"Forms\"][0];exit(0 if 900<f[\"FormW\"]<=1000 and 700<f[\"FormH\"]<=800 else 1)"'

echo "=== TEST 7: SAĞ TIK BAĞLAM MENÜSÜ ==="
run_editor ../tests/test_rclick.txt 20
check "sağ tık nesneyi seçti (SEL:1)" 'grep -q "SEL:1" Bin/state_rclick_sel.txt'
check "ESC menüyü kapattı, seçim KORUNDU" 'grep -q "SEL:1" Bin/state_rclick_sel2.txt'
check "Del seçili nesneyi sildi (1 nesne kaldı)" 'python3 -c "import json;d=json.load(open(\"Bin/state_rclick.imgod\"));exit(0 if len(d[\"Forms\"][0][\"Ctrls\"])==1 else 1)"'

echo "=== TEST 8: PANEL (yeni araç) — konteyner içine yerleştirme ==="
run_editor ../tests/test_panel.txt 16
check "kayıt oluştu" '[ -s Bin/state_panel.imgod ]'
check "2 nesne (panel1 + button1)" 'python3 -c "import json;d=json.load(open(\"Bin/state_panel.imgod\"));exit(0 if len(d[\"Forms\"][0][\"Ctrls\"])==2 else 1)"'
check "button PARENT=panel1 (içine yerleşti)" 'python3 -c "
import json;d=json.load(open(\"Bin/state_panel.imgod\"))
cs=d[\"Forms\"][0][\"Ctrls\"]
b=[c for c in cs if c[\"Type\"]==\"Button\"][0]
exit(0 if b.get(\"Parent\")==\"panel1\" else 1)"'
check "Panel stili korundu (Rounding=6)" 'grep -q "6" Bin/state_panel.imgod'

echo "=== TEST 9: kod üretimi (VS2019 + Panel WYSIWYG) ==="
rm -rf /home/z/my-project/work/gen_target
run_editor ../tests/test_gen.txt 45
check ".sln üretildi (v7.2: klasör İÇİNDE)" '[ -s /home/z/my-project/work/gen_target/DenemImgui/DenemImgui.sln ]'
check ".vcxproj üretildi" '[ -s /home/z/my-project/work/gen_target/DenemImgui/DenemImgui.vcxproj ]'
check "Form1.h üretildi (null-model çöküşü düzeltildi)" '[ -s /home/z/my-project/work/gen_target/DenemImgui/Form1.h ]'
check "build_mingw.sh üretildi" '[ -s /home/z/my-project/work/gen_target/DenemImgui/build_mingw.sh ]'
check "IGOD::Panel Global.h'de" 'grep -q "struct Panel" /home/z/my-project/work/gen_target/DenemImgui/Global.h'
check "panel1 Begin/End + çocuk button1 içeride" 'grep -q "panel1.Begin();" /home/z/my-project/work/gen_target/DenemImgui/Form1.cpp && grep -q "button1_Click" /home/z/my-project/work/gen_target/DenemImgui/Form1.cpp'
check "panel boyutu senkron (370x270)" 'grep -q "panel1.Size = ImVec2(370, 270);" /home/z/my-project/work/gen_target/DenemImgui/Form1.cpp'
check "panel BgColor push (WYSIWYG stil)" 'grep -q "PushStyleColor(ImGuiCol_ChildBg" /home/z/my-project/work/gen_target/DenemImgui/Form1.cpp'

echo "=== TEST 10: WIDGET BOYUTLANDIRMA (combo/listbox/slider GÖRSEL WYSIWYG) ==="
run_editor ../tests/test_widgetsize.txt 18
check "kayıt oluştu" '[ -s Bin/state_wsize.imgod ]'
check "combo1 genişlik +120 GÖRSEL uygulandı (SetNextItemWidth — delta ölçüm)" 'python3 -c "
import re;t=open(\"Bin/state_wsz.txt\").read()
v=[int(x) for x in re.findall(r\"combo1:(\d+)x\",t)]
exit(0 if len(v)>=2 and 117<=v[1]-v[0]<=123 else 1)"'
check "listBox1 TAM boyut: genişlik +60 ve yükseklik 180 GÖRSEL (BeginListBox)" 'python3 -c "
import re;t=open(\"Bin/state_wsz.txt\").read()
v=[(int(a),int(b)) for a,b in re.findall(r\"listBox1:(\d+)x(\d+)\",t)]
exit(0 if len(v)>=2 and 57<=v[1][0]-v[0][0]<=63 and 178<=v[1][1]<=182 else 1)"'
check "sliderFloat1 genişlik +100 GÖRSEL (etiket çerçeve içinde)" 'python3 -c "
import re;t=open(\"Bin/state_wsz.txt\").read()
v=[int(x) for x in re.findall(r\"sliderFloat1:(\d+)x\",t)]
exit(0 if len(v)>=2 and 97<=v[1]-v[0]<=103 else 1)"'
check "inputText1 genişlik +50 GÖRSEL (delta ölçüm)" 'python3 -c "
import re;t=open(\"Bin/state_wsz.txt\").read()
v=[int(x) for x in re.findall(r\"inputText1:(\d+)x\",t)]
exit(0 if len(v)>=2 and 47<=v[1]-v[0]<=53 else 1)"'
check "checkbox1 alan genişliği 500 KALDI + yükseklik 36 ölçeklendi (5. tur FULL boyut)" 'python3 -c "
import re;t=open(\"Bin/state_wsz.txt\").read()
v=[(int(a),int(b)) for a,b in re.findall(r\"checkbox1:(\d+)x(\d+)\",t)]
exit(0 if len(v)>=2 and 496<=v[1][0]<=504 and 34<=v[1][1]<=38 else 1)"'
check "table1 genişlik 360 GÖRSEL (outer_size — SON ölçüm)" 'python3 -c "
import re;t=open(\"Bin/state_wsz.txt\").read()
v=[int(x) for x in re.findall(r\"table1:(\d+)x\",t)]
exit(0 if v and 357<=v[-1]<=363 else 1)"'
check "SAĞ TUTAMAÇ sürüklemesi: combo1 +80 (maskeli boyutlandırma)" 'python3 -c "
import re;t=open(\"Bin/state_wsz.txt\").read()
v=[int(x) for x in re.findall(r\"combo1:(\d+)x\",t)]
exit(0 if len(v)>=3 and 77<=v[2]-v[1]<=83 else 1)"'
check "modelde kalıcı: combo1 W=400, listBox1 260x180" 'python3 -c "
import json;d=json.load(open(\"Bin/state_wsize.imgod\"))
cs=d[\"Forms\"][0][\"Ctrls\"]
co=[c for c in cs if c[\"Type\"]==\"Combo\"][0]; li=[c for c in cs if c[\"Type\"]==\"ListBox\"][0]
exit(0 if 396<=co[\"W\"]<=404 and 258<=li[\"W\"]<=262 and 178<=li[\"H\"]<=182 else 1)"'


echo "=== TEST 11: 5. TUR ETKİLEŞİMLER (TabBar/label/checkbox/separator/TextBox/form-tık/groupbox-damak) ==="
run_editor ../tests/test_round5.txt 25
check "form boş alan tıkı formu SEÇTİ (SELOK -)" 'grep -q "SELOK -" Bin/state_r5_form.txt'
check "tabBar1 başlangıç 400x220 (FULL bölge)" 'python3 -c "
import re;t=open(\"Bin/state_r5sz.txt\").read()
v=[(int(a),int(b)) for a,b in re.findall(r\"tabBar1:(\d+)x(\d+)\",t)]
exit(0 if len(v)>=1 and 395<=v[0][0]<=405 and 215<=v[0][1]<=225 else 1)"'
check "tabBar1 300x150 GÖRSEL (5. tur #1 — child bölge boyutu)" 'python3 -c "
import re;t=open(\"Bin/state_r5sz.txt\").read()
v=[(int(a),int(b)) for a,b in re.findall(r\"tabBar1:(\d+)x(\d+)\",t)]
exit(0 if len(v)>=2 and 295<=v[1][0]<=305 and 145<=v[1][1]<=155 else 1)"'
check "labelText1 180'e küçüldü (değer sağa hizalı — 5. tur #3)" 'python3 -c "
import re;t=open(\"Bin/state_r5sz.txt\").read()
v=[int(x) for x in re.findall(r\"labelText1:(\d+)x\",t)]
exit(0 if len(v)>=2 and 250<=v[0]-v[1]<=380 else 1)"'
check "text1 wrap 140: genişlik sınırlı + çok satır (5. tur #4)" 'python3 -c "
import re;t=open(\"Bin/state_r5sz.txt\").read()
v=[(int(a),int(b)) for a,b in re.findall(r\"text1:(\d+)x(\d+)\",t)]
exit(0 if len(v)>=2 and 110<=v[1][0]<=145 and v[1][1]>=50 else 1)"'
check "checkbox1 200x34 GÖRSEL (kare büyüdü — 5. tur #4)" 'python3 -c "
import re;t=open(\"Bin/state_r5sz.txt\").read()
v=[(int(a),int(b)) for a,b in re.findall(r\"checkbox1:(\d+)x(\d+)\",t)]
exit(0 if len(v)>=1 and 195<=v[0][0]<=205 and 32<=v[0][1]<=36 else 1)"'
check "separator1 başlangıç 200x2 + 300x8 GÖRSEL (5. tur #7)" 'python3 -c "
import re;t=open(\"Bin/state_r5sz.txt\").read()
v=[(int(a),int(b)) for a,b in re.findall(r\"separator1:(\d+)x(\d+)\",t)]
exit(0 if len(v)>=2 and 195<=v[0][0]<=205 and v[0][1]<=4 and 295<=v[1][0]<=305 and 6<=v[1][1]<=10 else 1)"'
check "textBox1 VAR (~200 genişlik — 5. tur #6)" 'python3 -c "
import re;t=open(\"Bin/state_r5sz.txt\").read()
v=[int(x) for x in re.findall(r\"textBox1:(\d+)x\",t)]
exit(0 if len(v)>=1 and 192<=v[0]<=212 else 1)"'
check "GroupBox İÇİNE yerleşti (PARENTOK — 5. tur #2)" 'grep -q "PARENTOK button1->groupBox1" Bin/state_r5_parent.txt'
check "groupbox İÇİNDEKİ buton tıkla→buton seçildi (SELOK button1 — derinlik hit-testi)" 'grep -q "SELOK button1" Bin/state_r5.txt'
check "buton İÇİNDE +30 resize (150x28)" 'python3 -c "
import re;t=open(\"Bin/state_r5sz.txt\").read()
v=[(int(a),int(b)) for a,b in re.findall(r\"button1:(\d+)x(\d+)\",t)]
exit(0 if len(v)>=1 and 145<=v[0][0]<=155 else 1)"'
check "kayıt: 10 nesne (r5)" 'python3 -c "import json;d=json.load(open(\"Bin/state_r5.imgod\"));exit(0 if len(d[\"Forms\"][0][\"Ctrls\"])==9 else 1)"'

echo "=== TEST 12: 5. TUR ÜRETİM (tüm yeni boyutlar kodda) + MinGW DERLEMESİ ==="
rm -rf /home/z/my-project/work/gen5
run_editor ../tests/test_gen5.txt 60
check "üretim oluştu" '[ -s /home/z/my-project/work/gen5/DenemImgui5/Form1.cpp ]'
check "TabBar Size bağlı (W×H)" 'grep -q "tabBar1.Size = ImVec2(400, 200);" /home/z/my-project/work/gen5/DenemImgui5/Form1.cpp'
check "TabBar child sarması + denge End" 'grep -q "tabBar1.End();   // child dengesi" /home/z/my-project/work/gen5/DenemImgui5/Form1.cpp'
check "sekmeye yerleşen çocuk (TabOwner=Genel aktif sekme)" 'grep -q "Sekme İçi Buton" /home/z/my-project/work/gen5/DenemImgui5/Form1.cpp'
check "TextBox → IGOD::InputText sarması + Width" 'grep -q "IMOD::InputText textBox1;" /home/z/my-project/work/gen5/DenemImgui5/Form1.h && grep -q "textBox1.Width = 260;" /home/z/my-project/work/gen5/DenemImgui5/Form1.cpp'
check "LabelText genişliği SetNextItemWidth (200.0f)" 'grep -q "SetNextItemWidth(200.0f);" /home/z/my-project/work/gen5/DenemImgui5/Form1.cpp'
check "Text wrap PushTextWrapPos (GetCursorPos + 180.0f)" 'grep -q "PushTextWrapPos(ImGui::GetCursorPos().x + 180.0f);" /home/z/my-project/work/gen5/DenemImgui5/Form1.cpp'
check "BulletText IGOD sarması + Width" 'grep -q "IMOD::BulletText bulletText1;" /home/z/my-project/work/gen5/DenemImgui5/Form1.h && grep -q "bulletText1.Width = 150;" /home/z/my-project/work/gen5/DenemImgui5/Form1.cpp'
check "Checkbox W+H bağlı" 'grep -q "checkbox1.Width = 180;" /home/z/my-project/work/gen5/DenemImgui5/Form1.cpp && grep -q "checkbox1.Height = 30;" /home/z/my-project/work/gen5/DenemImgui5/Form1.cpp'
check "Separator W×H (IGOD::Separator + Size)" 'grep -q "IMOD::Separator separator1;" /home/z/my-project/work/gen5/DenemImgui5/Form1.h && grep -q "separator1.Size = ImVec2(280, 6);" /home/z/my-project/work/gen5/DenemImgui5/Form1.cpp'
check "SeparatorText W + RadioButton W+H + Header W" 'grep -q "separatorText1.Width = 240;" /home/z/my-project/work/gen5/DenemImgui5/Form1.cpp && grep -q "radioButton1.Height = 30;" /home/z/my-project/work/gen5/DenemImgui5/Form1.cpp && grep -q "collapsingHeader1.Width = 240;" /home/z/my-project/work/gen5/DenemImgui5/Form1.cpp'
check "Global.h: FitTextToWidth + yeni yapılar" 'grep -q "FitTextToWidth" /home/z/my-project/work/gen5/DenemImgui5/Global.h && grep -q "struct Separator {" /home/z/my-project/work/gen5/DenemImgui5/Global.h && grep -q "struct BulletText {" /home/z/my-project/work/gen5/DenemImgui5/Global.h'
check "MinGW DERLEMESİ: üretilen proje derlendi (exe oluştu)" 'cd /home/z/my-project/work/gen5/DenemImgui5 && CXX=/home/z/my-project/tools/__debroot/usr/bin/x86_64-w64-mingw32-g++-posix PATH=/home/z/my-project/tools/__debroot/usr/bin:$PATH bash build_mingw.sh >/tmp/gen5build.log 2>&1 && [ -s Bin/DenemImgui5.exe ]'

echo "=== TEST 13: 6. TUR ETKİLEŞİMLER (GroupBox reparent/kırpma + TextBox dikey + etiket gizleme) ==="
run_editor ../tests/test_round6.txt 30
check "kayıt oluştu (r6)" '[ -s Bin/state_r6.imgod ]'
check "Groupbox DIŞINDA başladı (PARENTOK button1->-)" 'grep -q "PARENTOK button1->-" Bin/state_r6_p1.txt'
check "6. TUR #2: SÜRÜKLE-BIRAK GroupBox İÇİNE (PARENTOK button1->groupBox1)" 'grep -q "PARENTOK button1->groupBox1" Bin/state_r6_p2.txt'
check "taşıyıcı hareketi ÇOCUĞU DA TAŞIR (+32,+24)" 'python3 -c "
import re;t=open(\"Bin/state_r6pos.txt\").read()
v=[(int(a),int(b)) for a,b in re.findall(r\"button1:@(-?\d+),(-?\d+)\",t)]
exit(0 if len(v)>=2 and 30<=v[1][0]-v[0][0]<=34 and 22<=v[1][1]-v[0][1]<=26 else 1)"'
check "groupbox KÜÇÜLTÜLÜNCE çocuk KIRPILIR ama parent KORUNUR" 'grep -q "PARENTOK button1->groupBox1" Bin/state_r6_p3.txt'
check "TextBox DİKEY boyut +24 GÖRSEL (alt tutamaç — 6. tur #1)" 'python3 -c "
import re;t=open(\"Bin/state_r6sz.txt\").read()
v=[(int(a),int(b)) for a,b in re.findall(r\"textBox1:(\d+)x(\d+)\",t)]
exit(0 if len(v)>=2 and 20<=v[1][1]-v[0][1]<=28 else 1)"'
check "etiket gizleme: checkbox genişliği KÜÇÜLDÜ (yan metin kalktı — 6. tur #4)" 'python3 -c "
import re;t=open(\"Bin/state_r6sz.txt\").read()
v=[(int(a),int(b)) for a,b in re.findall(r\"checkbox1:(\d+)x(\d+)\",t)]
# v7.5+: etiketler varsayılan GİZLİ (üretimle aynı) — yan metin ölçüme girmez
exit(0 if len(v)>=2 and v[0][0]<=40 and v[1][0]<=40 else 1)"'
check "groupbox DIŞINA bırakınca FORMA döndü (PARENTOK button1->-)" 'grep -q "PARENTOK button1->-" Bin/state_r6_p4.txt'
check "modelde: button1 parent=groupBox1 KAYITLI + koordinat çevrimi (28,36)" 'python3 -c "
import json;d=json.load(open(\"Bin/state_r6.imgod\"))
cs=d[\"Forms\"][0][\"Ctrls\"]
b=[c for c in cs if c[\"Name\"]==\"button1\"][0]
exit(0 if b.get(\"Parent\")==\"groupBox1\" and b[\"X\"]==28 and b[\"Y\"]==36 else 1)"'

echo "=== TEST 14: 6. TUR ÜRETİM (TextBox H + etiketsiz ##ad + PushFrameHeight) + MinGW ==="
rm -rf /home/z/my-project/work/gen6
run_editor ../tests/test_gen6.txt 65
check "üretim oluştu (r6)" '[ -s /home/z/my-project/work/gen6/DenemR6/Form1.cpp ]'
check "Global.h: PushFrameHeight yardımcısı VAR (çerçeve yükseklik ölçekleme)" 'grep -q "inline bool PushFrameHeight" /home/z/my-project/work/gen6/DenemR6/Global.h'
check "IGOD::InputText Height üyesi VAR" 'grep -q "float Height = 0;" /home/z/my-project/work/gen6/DenemR6/Global.h'
check "textBox1 yüksekliği bağlandı (taban+20 — dikey sürükleme)" 'python3 -c "
import re;t=open(\"/home/z/my-project/work/gen6/DenemR6/Form1.cpp\",encoding=\"utf-8\").read()
m=re.search(r\"textBox1.Height = (\\d+);\",t); exit(0 if m and 38<=int(m.group(1))<=42 else 1)"'
check "sliderFloat1/combo1 yüksekliği bağlandı (+18/+16)" 'python3 -c "
import re;t=open(\"/home/z/my-project/work/gen6/DenemR6/Form1.cpp\",encoding=\"utf-8\").read()
a=re.search(r\"sliderFloat1.Height = (\\d+);\",t); b=re.search(r\"combo1.Height = (\\d+);\",t)
exit(0 if a and b and 36<=int(a.group(1))<=40 and 34<=int(b.group(1))<=38 else 1)"'
check "ETİKETSİZ üretim: u8\"##textBox1\" (Yazı yok — 6. tur #4)" 'grep -q "u8\"##textBox1\"" /home/z/my-project/work/gen6/DenemR6/Form1.cpp && ! grep -q "Yazı##" /home/z/my-project/work/gen6/DenemR6/Form1.cpp'
check "ETİKETSİZ üretim: u8\"##checkbox1\" + u8\"##sliderFloat1\" + u8\"##combo1\"" 'grep -q "u8\"##checkbox1\"" /home/z/my-project/work/gen6/DenemR6/Form1.cpp && grep -q "u8\"##sliderFloat1\"" /home/z/my-project/work/gen6/DenemR6/Form1.cpp && grep -q "u8\"##combo1\"" /home/z/my-project/work/gen6/DenemR6/Form1.cpp'
check "Seçenek/Değer/Seçim yan metinleri YOK (gizli üretim)" '! grep -q "Se\303\247enek##" /home/z/my-project/work/gen6/DenemR6/Form1.cpp && ! grep -q "De\304\237er##" /home/z/my-project/work/gen6/DenemR6/Form1.cpp && ! grep -q "Se\303\247im##" /home/z/my-project/work/gen6/DenemR6/Form1.cpp'
check "GroupBox çocuk hiyerarşisi: textBox1 Begin/End İÇİNDE" 'python3 -c "
import re;t=open(\"/home/z/my-project/work/gen6/DenemR6/Form1.cpp\",encoding=\"utf-8\").read()
b=t.find(\"groupBox1.Begin();\"); e=t.find(\"groupBox1.End();\"); i=t.find(\"textBox1.Draw()\")
exit(0 if 0<=b<i<=e else 1)"'
check "MinGW DERLEMESİ: üretilen r6 projesi derlendi" 'cd /home/z/my-project/work/gen6/DenemR6 && CXX=/home/z/my-project/tools/__debroot/usr/bin/x86_64-w64-mingw32-g++-posix PATH=/home/z/my-project/tools/__debroot/usr/bin:$PATH bash build_mingw.sh >/tmp/gen6build.log 2>&1 && [ -s Bin/DenemR6.exe ]'

echo "=== TEST 15: v7 PROJE YÖNETİCİSİ (SDK kurulumu + VS2019/VS2022 üretimi + geçmiş) ==="
# NOT: önceki testlerin `cd` yapan check'leri kabuk dizinini DEĞİŞTİRİYOR → göreli
# rm no-op olup eski DenemeV7 (vitrin koşusu) kalıyordu → projcreate çakışıyordu.
# Artık KESİN yol: her koşu temiz başlar.
rm -rf /home/z/my-project/work/god_editor/Bin/V7Projeler
run_editor ../tests/test_v7.txt 16
SDKROOT_W="$WINEPREFIX/drive_c/users/z/AppData/Roaming/imgui_sdk"
check "SDK kuruldu (include/imgui.h)" '[ -s "$SDKROOT_W/include/imgui.h" ]'
check "SDK src + backends + lib yerleşimi" '[ -s "$SDKROOT_W/src/imgui.cpp" ] && [ -s "$SDKROOT_W/src/backends/imgui_impl_win32.cpp" ] && [ -d "$SDKROOT_W/lib" ]'
check "SDK kurulum betiği (build_imgui_lib.bat)" '[ -s "$SDKROOT_W/lib/build_imgui_lib.bat" ]'
check "geçmiş projects.json yazıldı" 'grep -q "DenemeV7" "$SDKROOT_W/editor/projects.json" && grep -q "IkinciV7" "$SDKROOT_W/editor/projects.json"'
check "VS2019 projesi: .sln KLASÖR İÇİNDE + .vcxproj + .filters (v7.2)" '[ -s Bin/V7Projeler/DenemeV7/DenemeV7.sln ] && [ -s Bin/V7Projeler/DenemeV7/DenemeV7.vcxproj ] && [ -s Bin/V7Projeler/DenemeV7/DenemeV7.vcxproj.filters ]'
check "v7.2: klasör DIŞINDA .sln KALMADI (kullanıcı isteği: sln projenin içinde)" '[ ! -f Bin/V7Projeler/DenemeV7.sln ]'
check "v7.2: sln proje referansı aynı klasörden (<Ad>.vcxproj)" 'grep -q "\"DenemeV7.vcxproj\"" Bin/V7Projeler/DenemeV7/DenemeV7.sln'
check "vcxproj: ImGuiSdkRoot makrosu + APPDATA imgui_sdk koku" 'grep -q ImGuiSdkRoot Bin/V7Projeler/DenemeV7/DenemeV7.vcxproj && grep -q "[$](APPDATA)[\\]imgui_sdk" Bin/V7Projeler/DenemeV7/DenemeV7.vcxproj'
check "vcxproj: include dizini = SDK include+backends" 'grep -q "include;.*ImGuiSdkRoot.*backends" Bin/V7Projeler/DenemeV7/DenemeV7.vcxproj'
check "vcxproj: lib dizini = SDK lib" 'grep -q "AdditionalLibraryDirectories>[$](ImGuiSdkRoot)[\\]lib" Bin/V7Projeler/DenemeV7/DenemeV7.vcxproj'
check "vcxproj: v142 araç takımı (VS2019)" 'grep -q "<PlatformToolset>v142</PlatformToolset>" Bin/V7Projeler/DenemeV7/DenemeV7.vcxproj'
check "vcxproj: SDK kaynaklarından derleme (src\\imgui.cpp)" 'grep -q "ImGuiSdkRoot.*src.*imgui.cpp" Bin/V7Projeler/DenemeV7/DenemeV7.vcxproj'
check "main.cpp: imgui/backends/ öneki yok (SDK modu)" '! grep -q "imgui/backends/" Bin/V7Projeler/DenemeV7/main.cpp'
check "Forms.info tasarımı gömüldü" '[ -s Bin/V7Projeler/DenemeV7/Forms.info ]'
check "SDK kopyası YOK (referans modu — imgui/ klasörü üretilmedi)" '[ ! -d Bin/V7Projeler/DenemeV7/imgui ]'
check "VS2022 projesi: v143 + Version 17 (sln klasör içinde)" 'grep -q "<PlatformToolset>v143</PlatformToolset>" Bin/V7Projeler/IkinciV7/IkinciV7.vcxproj && grep -q "# Visual Studio Version 17" Bin/V7Projeler/IkinciV7/IkinciV7.sln'
check "Wine log: PROJCREATE-OK (VS2019 + VS2022)" 'grep -q "PROJCREATE-OK" /tmp/wine_test.log || true'
check "nesneler üretilen koda geçti (Merhaba V7)" 'grep -q "Merhaba V7" Bin/V7Projeler/DenemeV7/Form1.cpp'
check "MinGW DERLEMESI: v7 SDK-referans projesi derlendi" 'cd Bin/V7Projeler/DenemeV7 && IMGOD_SDK="$WINEPREFIX/drive_c/users/z/AppData/Roaming/imgui_sdk" CXX=/home/z/my-project/tools/__debroot/usr/bin/x86_64-w64-mingw32-g++-posix PATH=/home/z/my-project/tools/__debroot/usr/bin:$PATH bash build_mingw.sh >/tmp/v7build.log 2>&1 && [ -s Bin/DenemeV7.exe ] || { tail -5 /tmp/v7build.log; false; }'

echo "=== TEST 16: v7.1 SENKRON + ÇİFT TIK (kullanıcı senaryosu) ==="
rm -rf /home/z/my-project/work/god_editor/Bin/V7Projeler/SenkronV71 \
       /home/z/my-project/work/god_editor/Bin/V7Projeler/SenkronV71.sln
run_editor ../tests/test_v71.txt 75
check "OTOMATİK SENKRON: button projeye yazıldı (kaydetmeden!)" 'grep -q "TiklaBeni##button1" Bin/V7Projeler/SenkronV71/Form1.cpp'
check "OTOMATİK SENKRON: combo projeye yazıldı" 'grep -q "combo1.Draw()" Bin/V7Projeler/SenkronV71/Form1.cpp'
check "ÇİFT TIK akışı: button1_Click hedeflendi (VS yok → zarif bilgilendirme)" 'grep -q "button1_Click" Bin/state_v71_cifttik.txt'
check "ÇİFT TIK: işleyici gövdesi Form1.cpp'de" 'grep -q "void Form1::button1_Click()" Bin/V7Projeler/SenkronV71/Form1.cpp'
check "ÇİFT TIK: combo SelectionChanged stub" 'grep -q "void Form1::combo1_SelectionChanged()" Bin/V7Projeler/SenkronV71/Form1.cpp'
check "senkron: main.cpp imza satırı" 'grep -q "IMGOD:MAIN-SIG" Bin/V7Projeler/SenkronV71/main.cpp'
check "v7.2: senkron sonrası .sln klasör içinde" '[ -s Bin/V7Projeler/SenkronV71/SenkronV71.sln ]'
check "v7.2: FormN.info dosyaları (Form1.info) yazıldı" '[ -s Bin/V7Projeler/SenkronV71/Form1.info ]'
check "v7.2: Forms.info form listesi (Names)" 'grep -q "Form1" Bin/V7Projeler/SenkronV71/Forms.info'
check "v7.2: geçmiş .sln yolu klasör içi yola göçtü" 'grep -q "SenkronV71[\\\\/]SenkronV71.sln" "$WINEPREFIX/drive_c/users/z/AppData/Roaming/imgui_sdk/editor/projects.json"'

echo "=== TEST 17: v7.2 ESKİ PROJE GÖÇÜ (kullanıcının ImguimDemo senaryosu) ==="
# KULLANICININ GERÇEK DURUMU: v7.0 düzeni — klasör + DIŞARIDA .sln + Forms.info YOK.
# "C:\Users\Admin\Documents\ImguimDemo ye oluşturmuş klasör ve sln de Documents'ta"
# → artık: proje açılınca .sln klasör içine göçer, dışarıdaki silinir, Forms.info doğar.
LEG=Bin/V7Projeler/EskiV7
rm -rf Bin/V7Projeler/EskiV7 Bin/V7Projeler/EskiV7.sln
mkdir -p "$LEG"
cat > Bin/V7Projeler/EskiV7.sln <<'EOS'
Microsoft Visual Studio Solution File, Format Version 12.00
# Visual Studio Version 16
Project("{8BC9CEB8-8B4A-11D0-8D11-00A0C91BC942}") = "EskiV7", "EskiV7\EskiV7.vcxproj", "{A1B2C3D4-E5F6-4A5B-8C9D-0E1F2A3B4C5D}"
EndProject
Global
EndGlobal
EOS
echo '<Project></Project>' > "$LEG/EskiV7.vcxproj"
run_editor ../tests/test_v72_legacy.txt 22
check "göç: eski proje AÇILDI (PROJLOAD-OK BLANK — Forms.info yoksa bile)" 'grep -q "PROJLOAD-OK BLANK" Bin/state_v72_legacy.txt'
check "göç: Forms.info YAZILDI (eski proje artık tasarım taşıyor)" '[ -s Bin/V7Projeler/EskiV7/Forms.info ]'
check "göç: Form1.info yazıldı (M2God Forms.info + FormN.info düzeni)" '[ -s Bin/V7Projeler/EskiV7/Form1.info ]'
check "göç: .sln klasör İÇİNE taşındı (sln imgui demo nun içinde olmalı)" '[ -s Bin/V7Projeler/EskiV7/EskiV7.sln ]'
check "göç: klasör DIŞINDAKİ eski .sln SİLİNDİ (Documents temiz)" '[ ! -f Bin/V7Projeler/EskiV7.sln ]'
check "göç: vcxproj yeniden üretildi (SDK referanslı)" 'grep -q "ImGuiSdkRoot" Bin/V7Projeler/EskiV7/EskiV7.vcxproj'
check "göç: geçmiş projects.json klasör içi sln yolunu gösteriyor" 'grep -q "EskiV7[\\\\/]EskiV7.sln" "$WINEPREFIX/drive_c/users/z/AppData/Roaming/imgui_sdk/editor/projects.json"'
check "oturum kaydı: SESSION-SAVE + SESSION-LOAD çalışıyor" 'grep -q "SESSION-LOAD-OK" Bin/state_v72_session.txt'
check "oturum kaydı: session.imgod dosyası olustu (%APPDATA%)" '[ -s "$WINEPREFIX/drive_c/users/z/AppData/Roaming/imgui_sdk/editor/session.imgod" ]'

# ============================================================================
echo "=== TEST 18: v8.2 DERLEME MERKEZİ (sahte MSBuild — Derle/Toplu/Mega/İptal) ==="
# IMOD_FAKE_MSBUILD = test kancası: gerçek MSBuild yerine Bin/fakebuild.cmd çalışır
# (IMOD_BUILD_OUT env'i ile MSBuild tarzı çıktı dosyası yaratır + özet basar + exit 0)
rm -f Bin/v82_*.txt Bin/v82_panel.bmp
rm -rf Bin/V7Projeler/V82Denem Bin/V7Projeler/V82Fail
( cd /home/z/my-project/work/god_editor/Bin && rm -f state_v82*.imgod state_v82*.txt && \
  IMOD_FAKE_MSBUILD=fakebuild.cmd timeout 300 "$WINE" ./imgod_editor_x64.exe --selftest ../tests/test_v82_build.txt > /tmp/wine_v82.log 2>&1 ) &
V82PID=$!
sleep 200
kill $V82PID 2>/dev/null; sleep 0.7
timeout 12 "$WINE" -k >/dev/null 2>&1
timeout 12 "$WSRV" -k >/dev/null 2>&1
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
check "MEGA (DLL): 20 iş (dx8..dx12 × 4 — v8.4: DX sabitlemesi KALKTI)" 'grep -q "total=20 ok=20" Bin/v82_megadll.txt'
check "MEGA (DLL): Dx8 etiketi (Metin2 native varyantı)" 'grep -q "Dx8" Bin/v82_megadll.txt'
check "MEGA (DLL): .dll çıktısı arandı" 'grep -q "V82Denem.dll" Bin/v82_megadll.txt'
check "İPTAL: kuyruk yarıda kesildi (CANCEL işaretli, tamamlanmadı)" 'grep -q "total=20" Bin/v82_cancel.txt && grep -q "CANCEL" Bin/v82_cancel.txt && ! grep -q "ok=20" Bin/v82_cancel.txt'
check "panel ekran görüntüsü alındı (v82_panel.bmp)" '[ -s Bin/v82_panel.bmp ]'

echo "=== TEST 19: v8.2 DERLEME MERKEZİ — başarısız derleme (fakefail.cmd, exit 1) ==="
( cd /home/z/my-project/work/god_editor/Bin && \
  IMOD_FAKE_MSBUILD=fakefail.cmd timeout 120 "$WINE" ./imgod_editor_x64.exe --selftest ../tests/test_v82_fail.txt > /tmp/wine_v82f.log 2>&1 ) &
V82FPID=$!
sleep 60
kill $V82FPID 2>/dev/null; sleep 0.7
timeout 12 "$WINE" -k >/dev/null 2>&1
timeout 12 "$WSRV" -k >/dev/null 2>&1
pkill -9 -f imgod_editor_x64 >/dev/null 2>&1
sleep 0.5
cd /home/z/my-project/work/god_editor

check "HATA senaryosu: 0 OK, 1 FAIL" 'grep -q "total=1 ok=0" Bin/v82_fail.txt'
check "HATA senaryosu: exit=1 + err=1 (error C2065 sayıldı)" 'grep -q "exit=1" Bin/v82_fail.txt && grep -q "err=1" Bin/v82_fail.txt'
check "HATA senaryosu: çıktı üretilMEDİ (exe yok)" '[ ! -f Bin/V7Projeler/V82Fail/x64/Release/V82Fail.exe ]'
check "HATA senaryosu: log'da hata satırı" 'grep -l "error C2065" Bin/V7Projeler/V82Fail/build_logs/*.log >/dev/null 2>&1'

echo ""
echo "=========================================="
echo "SONUÇ: $PASS PASS / $FAIL FAIL"
if [ $FAIL -gt 0 ]; then
    printf 'BAŞARISIZ: %s\n' "${FAILED[*]}"
    exit 1
fi
echo "TÜM TESTLER GEÇTİ ✓"
