# IMGUI GOD SSS TIER — UI Editör + VS2019 Proje Oluşturucu + DERLEME MERKEZİ (v8.13)

M2GodWin32 Faz 2.30 evreninin **saf Dear ImGui** dönüşümü: WYSIWYG form tasarımcısı +
kod üreticisi + **Proje Yöneticisi**. Editör tamamen ImGui ile çizilir; ürettiği projeler
VS2019/VS2022/VS2017 (v142/v143/v141) VEYA MinGW ile derlenir (DX9/DX10/DX11/DX12/OpenGL3).

## v7 — YENİ: Proje Oluşturucu + Projelerim + imgui_sdk

Kullanıcı talebi: *"proje ismi girip vs2019 C++ sln oluşturucak, projelerim geçmişi olacak...
AppData Roaming'e imgui_sdk klasörü... proje ayarlarında lib, include olarak eklesin...
formda bir şeye tıkladığımda VS2019 açılsın."*

1. **YENİ PROJE OLUŞTUR (başlangıç ekranı 1. bölüm / menü Proje / Ctrl+Shift+N)**
   - Proje adı + konum (varsayılan `%USERPROFILE%\Documents`) + **isteğe bağlı VS seçimi**
     (VS2019 *varsayılan — v142* / VS2022 — v143 / VS2017 — v141 / **Seçme — otomatik**).
   - Motor + tema seçimi; "Üretince Visual Studio'da aç" kutusu.
   - **PROJEYİ OLUŞTUR** düğmesi → tam VS2019 C++ çözümü doğar:
     `<Konum>/<Ad>/<Ad>.vcxproj` + `.vcxproj.filters` + `<Konum>/<Ad>.sln` +
     `main.cpp`, `Global.h` (IGOD SDK), `<Form>.cpp/.h`, `Forms.info` (tasarım),
     `fonts/`, `build_mingw.sh`, `README.md`.
   - **Düğmeye tıklanınca VS2019 AÇILIR** (vswhere → devenv `<sln>`; Faz 2.30 akışı):
     `vsint::LaunchSolutionInVS` önce seçilen yılı, sonra VS2019'u, en son `.sln`
     varsayılan ilişkilendirmesini dener.
2. **Projelerim — Geçmiş (başlangıç ekranı 2. bölüm / menü Proje / Ctrl+Shift+P)**
   - Editörden oluşturulan TÜM projeler: ad, oluşturulma, son açılış, VS, motor, klasör.
   - Satır eylemleri: **VS'de Aç** (devenv) · **Klasör** (explorer) · **Tasarım**
     (Forms.info'yu editöre geri yükle) · **Yaz** (güncel tasarımı projeye yeniden bas,
     F7) · **Sil** (geçmişten; disk dokunulmaz). Çift tık = VS'de aç.
   - Kalıcı: `%APPDATA%\imgui_sdk\editor\projects.json` (LIFO — en yeni başta).
3. **ImGui SDK = `%APPDATA%\imgui_sdk` (artık her projeye kopya YOK)**
   - Editör İLK AÇILIŞTA AppData Roaming'de `imgui_sdk` klasörünü KURAR (yanındaki
     resmî Dear ImGui 1.91.8 paketinden — 18 backend, tümü). Zip'e gerek kalmadan.
   - `imgui_sdk.zip` (ayrı teslim) aynı içeriği el ile kurmak içindir: `%APPDATA%`'ya
     açınca `imgui_sdk` klasörü hazır olur.
   - Üretilen `.vcxproj` SDK'yı REFERANS alır:
     ```xml
     <ImGuiSdkRoot Condition="'$(ImGuiSdkRoot)' == ''">$(APPDATA)\imgui_sdk</ImGuiSdkRoot>
     <AdditionalIncludeDirectories>$(ImGuiSdkRoot)\include;$(ImGuiSdkRoot)\include\backends;...</AdditionalIncludeDirectories>
     <AdditionalLibraryDirectories>$(ImGuiSdkRoot)\lib;...</AdditionalLibraryDirectories>
     <ClCompile Include="$(ImGuiSdkRoot)\src\imgui.cpp" /> ... (SDK'dan derlenir)
     ```
   - `lib\` başlangıçta boştur (istemeye bağlı `build_imgui_lib.bat` ile `imgui.lib`
     üretilebilir); projeler SDK kaynaklarını doğrudan derlediği için lib olmadan da
     derlenir. Eski kopya modu korunur: `gen` selftest komutu / v6 akışı.
4. **Gizli hata avları (bu tur)**
   - v6'da başlangıç ekranı HİÇ çizilmiyordu (`welcome=1` iken `nullptr` geçiliyor,
     `es && es->welcome` koşulu yüzünden) → durum artık her zaman iletilir; `--open`
     akışındaki gizli null-deref de böylece giderildi.
   - Üretilen `ImGui::Text(u8"...")` çağrıları printf biçim dizisiydi: metinde `%`
     olan içerik (`%APPDATA%` gibi) BOZUK basılıyordu → artık `Text("%s", ...)`
     (canvas'ın zaten yaptığı gibi — tam WYSIWYG).
   - `build_mingw.sh` SDK çözümlemesi: `IMGOD_SDK` (doğrudan kök) yoksa
     `APPDATA/imgui_sdk` (MSYS/Git-Bash'te ters bölü düzeltmesiyle).

## Çalıştırma
- `Bin/imgod_editor_x64.exe` — hazır derlenmiş x64 editör (DX11; `--backend dx9|dx10|opengl3`)
- Kaynaktan: `./build.sh` (x86_64-w64-mingw32-g++-posix) → `Bin/imgod_editor_x64.exe`
- Kaynak modüller: `imgod json catalog model forms theme vsint sdkint projmgr buildint codegen
  ui_editor canvas props objstyle editor_main` (v8.2 yenisi: **buildint** — Derleme Merkezi)

## Test paketi
`cd tests && ./run_tests.sh` (Wine + Xvfb altında; **19 senaryo / 147 doğrulama — hepsi PASS**)
- TEST 20 (v8.3): Diyalog z-sırası e2e — `tests/run_v83_only.sh` + `test_v83_z.txt`:
  RED (düzeltsiz) derlemede `order=0` + form-örtüşme bölgesindeki tık FORM tarafından
  yutulur; GREEN (v8.3) derlemede `order=1` + tık panelE ulaşır (`bit=x64`) + Xvfb
  ekran görüntüsüyle görsel doğrulama (`x11snap` — uygulama içi GDI BitBlt Wine+DX11'de
  siyah çıkar). `buildz/buildclick/buildsel` selftest kancaları.
- TEST 18/19 (v8.2): Derleme Merkezi e2e — DERLE/TOPLU(4)/MEGA(20)/DLL-mega(4)/İPTAL/
  hata senaryosu; sahte MSBuild (`IMOD_FAKE_MSBUILD=fakebuild.cmd`) çıktı dosyası yaratır,
  log'a vcxproj backend satırını basar (DX geçişlerinin dosyalara İŞLENDİĞİNİN kanıtı).
- TEST 15 (v7): SDK otomatik kurulumu, VS2019+VS2022 üretimi, `$(ImGuiSdkRoot)` include/lib
  yolları, filters, Forms.info, kopya-olmayan referans modu, geçmiş JSON'u ve üretilen
  projenin **MinGW ile SDK'dan derlenip çalışması** (exe Wine altında ekran görüntüsüyle doğrulandı).
- Ayrıca taşınabilir mantık testi: `tests/test_v7_logic.cpp` (51 doğrulama — sdkint/projmgr/
  codegen SDK modu; Linux'ta g++ ile derlenir, Wine gerektirmez).

## Dosyalar
```
src/sdkint.{h,cpp}    ImGui SDK yöneticisi (%APPDATA%\imgui_sdk kurulum/sorgu/bat)
src/projmgr.{h,cpp}   Proje Yöneticisi (oluşturma + geçmiş + VS açma + tasarım yaz/oku + oturum kaydı)
src/vsint.{h,cpp}     +vswhere keşfi (2017/2019/2022) + devenv başlatma + ProjectsOfSolution
src/codegen.cpp       SDK-referanslı .vcxproj/.filters/.sln (v141/v142/v143) + %s güvenli metin
src/ui_editor.cpp     Başlangıç ekranı v7 (yeni proje + Projelerim) + Proje menüsü + F7/Ctrl+Shift+N/P
imgui/                Resmî Dear ImGui 1.91.8 (çekirdek + TÜM backend'ler — SDK kurulum kaynağı)
tests/                17 Wine senaryosu + mantık testleri (v7..v8.4) + make_sdk.cpp
                      test_v84_logic.cpp: MEGA klasör yapısı + backend başlı DLL üretimi (71 doğrulama)
                      v84_compile_dlls.sh: üretilen 5 DX × x64/x86 DLL'leri MinGW ile derler
                      run_v84_only.sh: MEGA e2e (Wine) — 20 iş + klasör yapısı (28 doğrulama)
                      test_v85_logic.cpp: sahne çöküş düzeltmesi doğrulamaları (28 kontrol)
                      test_v73_logic.cpp: form geçişi API + fw göçü/koruma (38 doğrulama)
                      test_v73_e2e.cpp / test_v73_migrate.cpp: gerçek SDK + gerçek proje
                      ile uçtan uca üretim + MinGW derlemesi (bağımsız çalıştırılır)
```

## Sürüm notları
- v8.13: **BOYUTLANDIRMA HİZALAMASI (resize snaplines) + RAKİP-AI ANALİZİ P0 DÜZELTMELERİ**.
  **1) x1 — BÜYÜT/KÜÇÜLT HİZALAMASI** (kullanıcı: "nesneyi büyütürken/küçültürken de
  hizalayabileyim — yan yana 2 buton, alt kenardan büyütürken yanındaki butonun
  hizasına hizalanabilsin; yalnız alt değil TÜM kenar/köşelerde olsun"):
  `snap::CalcResize` — hareketli tutamaç kenarı hedeflerin ÜÇ hattına (aynı kenar /
  karşı kenar / merkez) yapışır; beraberlikte yön → aynı>karşı>merkez; sabit kenar
  ASLA itilmez; hizalanan eksende ızgara EZİLİR (v8.12 kuralı), ALT geçici kapatır;
  kılavuz çizgisi ortak çizimde (merkez → turuncu). Hata düzeltmeleri: grup kutusu
  önceki karenin çizim boyutundan okunduğundan snap'li sonuç SALINIYORDU (30↔32) —
  artık ham kenarlardan; `sizehold` selftest komutu (e2e).
  **2) x2 — rakip AI incelemesinin P0'ları (tümü DOĞRULANDI ve düzeltildi):**
  ListBox SelectionChanged (Draw hep `return false` döndürüyordu — artık seçim
  değişince true); Menu Commands (`cmds.empty() continue` TÜM komutları yutuyordu);
  eksik olay bağları: Button Held, SliderFloat Deactivated, ProgressBar/Panel/
  ChildWindow/PlotLines Hovered, CollapsingHeader/TreeNode Toggled, TabBar
  TabChanged, Popup Opened/Closed; FontRef artık gerçekten yüklenir (Load/Push/Pop,
  fonts/ klasörü); RadioButton tıklamada seçilir + RadioGroup ("Group" özelliği —
  WinForms karşılığı, senkron üretilir); ayrıca özel işleyici adları artık
  ÇAĞRILARDA da kullanılıyor (eski kod prototipi lb_Sel yapıp çağrıyı
  listBox1_SelectionChanged yapan üretilen projeyi DERLENMEZ hale getiriyordu).
  **Doğrulama:** test_v813_logic 63 PASS (birim + akış + üretim + Global.h ve
  Form1.cpp GERÇEK Mingw sözdizim derlemesi); katalog↔codegen olay guard'ı
  (rakibin önerisi: katalogda görünen her olay bağlanmalı); Wine e2e 11 PASS
  (kullanıcı senaryosu: alt +6 → komşu altı 352/Height 32; grid dışı hat 350;
  sağ kenar → komşu soluna bitişik Width 129; ızgara korunumu 48); regresyonlar
  v8.11=21, v8.12=11 e2e + tüm birim paketi 0 FAIL; x11snap görsel kanıtları.
- v8.12: **SNAPLINE > IZGARA** (kullanıcı: "boyutlar buton1 120x32, buton2 104x24
  olunca ORTALAMA olmuyor — sadece üst ve alt kenar oluyor; ORTA da olabilmeli").
  **KÖK NEDEN:** ızgara (GRID_SIZE=8) yumuşatması snap hesabından ÖNCE
  uygulanıyordu; 32/24 yükseklik farkında ORTA durak = üst+4 = 324 sekizin
  katı OLMADIĞINDAN fare oraya hiç gelemiyor, üst(320)/alt(328) d=0 ile
  kazanıyordu (v8.11 e2e'leri "snap off" ile yapıldığından eksik testte
  görünmüyordu). **ÇÖZÜM (src/canvas.cpp):** VS kuralı — 1) HAM konum;
  2) snap adayları HAM'dan; 3) aday VARSA ızgarayı EZER, aday YOKSA klasik
  8'lik yuvarlama. Sıralı duraklar (320/324/328, 320/316/312), beraberlikte
  yön, çoklu çizgiler, ALT-geçici-kapatma HEP korundu.
  **Doğrulama:** birim test_v812_logic 30 PASS (eski akış ORTA'yı kaçırıyor /
  yenisi yakalıyor kanıtı dahil); Wine e2e IZGARA AÇIK 11 PASS (324, 328,
  316 — 316 ızgaraya uymaz! — ve ızgara korunumu 320); regresyon v8.8=47,
  v8.9=36, v8.10=50, v8.11=27 birim + v8.11 e2e 21 PASS; x11snap görsel
  kanıtı (turuncu merkez hattı ızgara açıkken yakalanır).
- v8.11: **SIRALI DURAK (üst→ORTA→alt) + Ctrl+Z/Y ODAĞI** (kullanıcı: "üstten
  aşağı kaydırınca ALT değil ORTA'yı ayarlatsın; yine aşağı indirirsem ALT
  kenarı ayarlatsın; aşağıdan yukarı da aynı şekilde" + "Ctrl+Z/Y son değişen
  NESNE odaklanmalı, formu değil"). v8.9 diktatörlüğü kaldırıldı: en yakın
  aday kazanır, YÖN yalnız BERABERLİKTE bağlar (çeken kazanır) → 320/324/328
  durakları sırayla, hiçbiri atlanmaz; Ctrl+Z/Y imza farkıyla değişen nesneyi
  (silinense geri döndüğü nesneyi) odaklar, form değiştiyse FORM kalır.
  Birim 27+25 PASS; e2e 21 PASS (v812 paketinde test_v811_* sürüyor).
- v8.10: **ÇOKLU KILAVUZ + ORTAYA (MERKEZ) HİZASI** (kullanıcı: "aynı boyutlardaki
  butonlarda tek çizgi gözüküyor — yataydaysa hem ÜST hem ALT, dikeydeyse hem
  SOL hem SAĞ çizgi görünsün" + "otomatik eşitleme x/y'ye değil ORTAYA da
  olsun — label yazısı ile button yazısı aynı hatta görünsün").
  **1) ÇOKLU KILAVUZ (src/snap.h `Collect`):** hizalama düzeltmesi UYGULANDIKTAN
  sonra eşleşen HER kenar/merkez çifti için AYRI kılavuz çizgisi üretilir.
  Eş boyutlu iki nesne hizalanınca ÜST+ALT (yan yanaysa) VE SOL+SAĞ (alt
  üstteyse) çizgilerin İKİSİ birden çizilir (v8.8/v8.9'da tek kazanan kenarın
  çizgisi görünüyordu). Merkez hattı, aynı eksende İKİ kenar çizgisi de
  aktifse bastırılır (eş boyutta tam ortadan geçer — gürültü olur; VS davranışı).
  **2) ORTAYA HİZASI (src/snap.h `Dirs`):** sürükleme yönü ölü bölge (±1.5 px) +
  BİRİNCİL EKSEN kuralıyla hesaplanır: BASKIN eksen yönlü kalır, zayıf eksen
  "hareketsiz" sayılır. Label'i butonun yanına YATAY sürüklerken elle gelen
  küçük dikey kayma artık alt/üst kenarı dayatmaz → merkez-merkez (ORTAYA)
  hizası kazanır: label yazısı ile button yazısı AYNI HATTA görünür ve bu
  merkez hattı TURUNCU çizgiyle gösterilir (kenar hatları MAVİ kalır).
  Saf dikey sürüklemede v8.9 yön kuralı (yukarı→üst, aşağı→alt) AYNEN sürer.
  **Doğrulama:** mantık testleri 691 PASS / 0 FAIL (yenisi: v8.10 = 50 test —
  Dirs baskınlık/eşitlik, eş boyut üst+alt/sol+sağ, merkez tek çizgi, karışık
  kenar+merkez, form kenarı, v8.9 regresyonu, kaynak işaretleri); Wine e2e
  11 PASS / 0 FAIL (eş boyut yan yana İKİ yatay çizgi — üst üste binmeden,
  alt üste İKİ dikey çizgi, label↔button merkez hattı tek turuncu, v8.9 yön
  eşitliği 60/66 sürüyor) + x11snap piksel/VLM görsel kanıtı.
- v8.9: **SNAPLINE YÖN KURALI — üst/alt eşitsizlik düzeltmesi** (kullanıcı: "bazı
  objeler alt kenara, bazı objeler üst kenarına göre hizalıyor; bu eşit olmalı —
  yukarı sürüklersem yukarı kenar, aşağı sürüklüyorsam aşağı kenar gibi").
  KÖK NEDEN: v8.8'de üst/alt/merkez adayları arasından SALT "en yakın" kazanıyor;
  boyları biraz farklı nesnelerde (Δh ≤ 12 px) aynı bölgede üç aday birden eşik
  içinde kalıyor ve 1 px'lik fare oynaması kazanan kenarı üst↔merkez↔alt
  arasında ZIPLATIYORDU (rastgele görünüyordu).
  **v8.9 KURALI (src/snap.h + src/canvas.cpp):** sürükleme YÖNÜ (eksen başına
  net fare deltası, ±1.5 px ölü bölge) hizalanacak kenarı belirler:
  - YUKARI sürükleme → **ÜST kenar** hizası (eşik 6 px içindeyse KESİN kazanır —
    merkez/alt kenar daha yakın olsa bile);
  - AŞAĞI → **ALT kenar**; SOLA → **SOL**; SAĞA → **SAĞ**;
  - yön kenarı hiçbir nesnede yakında değilse v8.8 "en yakın aday" düşüşü
    (x2 senaryosu korunur: sağa sürüklerken sol kenarlar yine hizalanabilir);
  - eksende net hareket yoksa (saf dikey/saf yatay sürüklemede öteki eksen)
    v8.8 davranışı aynen sürer.
  Sonuç: aynı konuma yukarı sürükleyince ÜST kenar, aşağı sürükleyince ALT
  kenar hizalanır (Wine e2e ile kanıtlandı: aynı ara konum y=62 → yukarı=60,
  aşağı=66); tek yönlü sürükleme boyunca kenar seçimi asla değişmez.
  Ayrıca form pseudo-hedefine sızan işaretçinin kapsam dışı okunması (UB)
  kapatıldı — hedef dikdörtgeni artık adayda DEĞERLE saklanıyor.
- v8.5: **SAHNE ÇÖKÜŞÜ DÜZELTMESİ** (kullanıcı: "panel=scene iken hep crash yedik —
  mt2hook kırmızı kutu çalışıyor, bu sistemi kullan"). mt2hook v2.4 (kanıtlanmış) ile
  ImGui DLL'i arasındaki 4 fark kapatıldı:
  1) **Oyun penceresi alt sınıfı KALDIRILDI** (en güçlü çöküş kaynağı): v8.1-v8.4
     `SetWindowLongPtrW(GWLP_WNDPROC)` + `ImGui_ImplWin32_WndProcHandler` kullanıyordu —
     konağın pencere thread'i ile render thread'i farklıysa ImGui bağlamına iki thread'den
     eşzamanlı erişim = yığın bozulması. mt2hook'ta alt sınıf yok. v8.5 girdi:
     GetAsyncKeyState yoklaması (fare/tuşlar/kenar algılama + ToUnicode karakter) +
     tekerlek için KENDİ gizli penceresinde RAW INPUT (RIDEV_INPUTSINK, izlemeci;
     deltalar atomik sayaçta birikir — ImGui'e yalnız oyun thread'i dokunur).
  2) **Probe (mini cihaz) default KAPALI** (`IMOD_SCENE_PROBE=1` ile açılır): oyun
     render ederken başka thread'den D3D cihazı yaratmak sarmalayıcı d3d8.dll'lerde
     yarış. Bilinen yol tablosu (metin2client.exe+0x47EB34, metin2clientaa.exe
     +0x280C8C — GfxApiFinder v1.4 doğrulaması) + exe-desen tarama ikisi de SALT OKUMA.
  3) **Get* hr-kontrollü geri koyma**: PUREDEVICE'de GetRenderState/GetTexture/...
     INVALIDCALL olur ve çıkış değişkenine DOKUNMAZ — başarısız okunan durumu geri
     koymak (özellikle SetTexture(çöp_işaretçi)) çöşerdi. Yalnız D3D_OK alınanlar
     geri konur; GetTexture referansı da düzgün bırakılır (v8.1'de her karede
     doku referansı sızıyordu).
  4) **DrawPrimitiveUP parçalı** (8192 üçgen/dilim): D3D8'in çağrı başına üçgen
     sınırı (65535) — geniş ImGui kareleri sarmalayıcılarda çökertiyordu.
  Ek: minimize'da kare atlama (DisplaySize=0 koruması); sahne modundan düşüşte
  pencere cihazını yalnız render thread kurar. Sahne e2e (Wine, Metin2 bellek
  simülasyonu — heap vtable + bilinen yol + yemeler): 63/63 PASS (formlar sahnede,
  F9 çift yönlü, INSERT, bekçi, canlılık). fw=11 → 12 (eski projeler otomatik alır).
- v8.4: **MEGA DERLE KLASÖR YAPISI + BACKEND BAŞLI DLL ÜRETİMİ + DX8** (kullanıcı:
  "Mega'da Release\dx8\ImguimDemo.dll, Release\dx9\... Release\dx12\... aynısı
  Debug için — hem Debug hem Release derlenecek").
  1) **MEGA artık her DX'i KENDİ klasörüne derler** (MSBuild `-p:OutDir`):
     `<sln>\Release\dx8\Ad.dll ... <sln>\Release\dx12\Ad.dll` + aynısı `Debug\`
     altında (x86 = ana klasör — Metin2 enjeksiyonu; x64 = `\x64` alt klasörü).
     DLL mega = dx8..dx12 (20 iş), EXE mega = dx9..dx12+opengl3 (20 iş); v8.2'deki
     "DLL'de mega 4'e iner" kısıtı KALKTI. OutDir tırnak kaçışı Windows arg
     ayrıştırıcısına göre çift tersbölüştürle gönderilir.
  2) **DLL üretimi seçili DX'i kullanır** ("hep DX11" kısıtı kalktı): dx9/dx10/dx11/dx12
     imgui backend'leriyle (pencere başına cihaz/zincir; dx12 = InitInfo API + flip
     modeli + pencere başına komut altyapısı), **dx8 = dllmain içine gömülü ÖZEL
     sabit-işlev D3D8 çizere** (ImGui'nin DX8 backend'i yok; d3d8.h modern Windows
     SDK'da bulunmadığından d3d8.dll DİNAMİK yüklenir, vtable ABI slotları resmi
     d3d8.h'den doğrulandı — mt2hook v2.4 + sahne bloğu tekniği).
  3) Sahne bloğu (Panel: SCENE) tüm varyantlarda değişmez: oyunun motorunu otomatik
     bulur (D3D8/D3D9) — Metin2'de formlar oyunun KENDİ cihazında çizilir.
  4) SDK modunda imgui_impl_* başlık include'ları düz adla çözülür (önek sıyırma —
     kullanıcı projeleri v7.7'den beri böyle derleniyordu; şablon ile SDK yerleşimi
     hizaya getirildi). MAIN-SIG fw=10 → 11 (eski projeler otomatik yeni şablonu alır).
  Testler: mantık 71 yeni + 51 v82 (güncellendi) + eski sürümler yeşil; üretilen
  10 DLL varyantı (5 DX × x64/x86) + 10 SCENE varyantı MinGW ile DERLENDİ; e2e
  (Wine, sahte MSBuild): 20 iş 20 OK + 20 çıktı dosyası kullanıcının alıntıladığı
  klasörlerde + -p:OutDir komut satırında + DX geri dönüşü (28/28). v8.3 z-sırası
  regresyonu 4/4 yeşil.
- v8.3: **DİYALOG Z-SIRASI DÜZELTMESİ** (kullanıcı: "derleme merkezi imgui editordeki
  formun arkasında kalıyor tıklanmıyo") — canvas her karede tasarım formunu görüntü
  yığınının en önüne taşıdığı için Derleme Merkezi gibi diyaloglar formun ARKASINDA
  kalıp tıklanamıyordu. İki katmanlı çözüm: (1) canvas, diyalog açıkken formu öne
  taşımayı askıya alır; (2) kare sonunda açık diyaloğu en öne taşıyan guard (forma
  tıklansa bile panel kaçmaz). TÜM diyaloglar kapsamda (Kod Üret, Projelerim, Yeni
  Proje, Hakkında). Red/green e2e kanıt: RED'de order=0 + form-örtüşme tıkı yutuldu;
  GREEN'de order=1 + tık panelE ulaştı (bit=x64) + görsel doğrulama. v8.2 derleme
  akışları 20/20 regresyondan geçti.
- v8.0: **Panel: SCENE — formlar OYUNUN SAHNESİNDE (lpd3d gibi sahne yüklemesi)**
  (kullanıcı: "panelde scene mod olacak — lpd3d gibi sahne yüklemesi yani").
  "Proje: DLL" iken panel değeri artık ÜÇ durumlu: **VAR → YOK → SCENE** (düğme
  tıklamayla döngü yapar; EXE'de SCENE yok — oyun süreci olmadığı için anlamsız).
  SCENE'de üretilen DLL, oyuna enjekte edilince:
  - **API tespiti**: yüklü grafik DLL'leri + OYUN EXE İÇAAT TABLOSU (statik
    import = KESİN kanıt) → D3D8/D3D9 (Metin2 = D3D8) — GfxApiFinder v1.4 yöntemi.
  - **Cihaz bulma**: oyun exesininin yazılabilir bölgeleri taranır (exe-desen);
    `[exe+0x...] = IDirect3DDevice8/9*` yolu bulunur; çoklu adayda `[adres-4]`
    komşusu IDirect3D* (ms_lpd3) olan aday tercih edilir — mt2hook v2.4 bulucusu.
  - **EndScene vtable kancası** kurulur (kendini onarır); formlar oyunun KENDİ
    cihazında/sahnesinde çizilir (fixed-function TL — mt2hook "kırmızı kutu"
    tekniğinin ImGui'li hali). Girdi: oyun penceresi alt sınıflanır.
  - **F9**: çalışma anında SAHNE ↔ DIŞARIDA (sahne ↔ bağımsız pencereler);
    **INSERT** her modda gizle/geri aç. `scene.log` DLL'in yanına yazılır
    (cihaz yolu + kare sayısı; probe çıktısıyla aynı format).
  - Forms.info'da yeni `PanelScene` anahtarı; fw=9 göçü: eski DLL projeleri
    ilk senkronda otomatik sahne kodunu alır. Test: 64-bit D3D8 oyunu +
    enjeksiyon → 16/16 doğrulama (cihaz yolu, sahne içi çizim, F9/INSERT,
    çökme yok) + VAR/YOK regresyonları 18/18.
- v7.9: **F9 = Panel VAR ↔ YOK ÇALIŞMA ANINDA** (kullanıcı: "çifte özellik — F9'a
  basınca panel yok gibi olsun, tekrar basınca panel var") — YALNIZ DLL üretiminde:
  VAR'dayken F9 → formlar OYUN penceresinden KOPAR (bağımsız pencere, dışarı taşınabilir);
  YOK'ken F9 → konak bulunup formlar YENİDEN konağa bağlanır + içine çekilir (kelepçe geri).
  `imod_mode()` export'u F9 ile aynı işi yapar. dllmain.cpp fw=8 göçü: eski DLL projeleri
  ilk senkronda otomatik F9'lu dllmain.cpp'e yükseltilir.
  **ALT-TAB IŞINLANMA DÜZELTMESİ** (kullanıcı: "nesneyi seçtim, alt-tab ile gezindim,
  dönüp tıklayınca seçili nesne tıkladığım yere taşınmış") — kaçan WM_LBUTTONUP'a
  üç katman koruma: WM_KILLFOCUS → canvas::CancelDrag(), kare güvenliği (tuş basılı
  değilse sürükleme iptal), sürükleme yalnız geçerli fare konumunda uygulanır.
- v7.5: **PANEL ANLAMI DÜZELTİLDİ** (kullanıcı: "panel olayını yanlış anlamışsın") —
  **Panel: VAR** = 'IMOD — Uygulama' konak penceresi VAR (formlar panel içinde yüzer),
  **Panel: YOK** = çerçeve YOK: form KENDİ çerçevesiz (WS_POPUP) penceresiyle
  masaüstünde — ImGui başlık çubuğundan SÜRÜKLENİR, kenarlarından BOYUTLANIR,
  sağ üstte X düğmesi, görev çubuğunda düğmesi var. Eski Forms.info'ların
  `PanelApp` anahtarı göçte TERSLENİR (projenin modu değişmez), yeni anahtar `PanelVar`,
  main.cpp fw=4 göçü. Her iki mod MinGW+Wine altında derlenip görüntülendi;
  sürükleme/boyutlandırma hit-test'i (WM_NCHITTEST) 10/10 doğrulandı.
- v7.4: **IMOD adı** (IGOD→IMOD, eski ad alias), **CloseForm** (tam kapatma — state sıfırlanır),
  **Panel: VAR/YOK** (v7.5'te anlamı düzeltildi), **açılış formu
  işaretleme** (★), etiketler varsayılan gizli, imgui.ini kapalı (her açılışta tasarım boyutu),
  main.cpp fw=3 göçü, form boyut/başlık imzada (boyut değişince pencere güncellenir)
- v7.3: formlar arası geçiş API'si (GotoForm/ShowForm/HideForm/Find + FormBase::Name),
  main.cpp fw=2 göçü, Click işleyici ipucu, üretilen README'ye geçiş belgeleri
- v7.2: satır düğmeleri tek tık, .sln klasör içine, eski proje göçü + tasarım yükleme,
  çalışan VS'ye bağlanma (yeni örnek açılmaz), etiket düğmesi çökmesi, oturum kaydı
- v7.1: otomatik senkron + çift tık → işleyiciye git + gövde koruma
- v7: proje oluşturucu + geçmiş + imgui_sdk referans modu
- v6: TextBox dikey boyut, groupbox reparent/kırpma, etiket gizleme (önceki README'ler zip içinde)

## v8.8 — ALT-TAB KORUMASI + YARIM-KARE KALKANI + SNAPLINE HİZALAMA KILAVUZLARI

### 1) ALT-TAB: SAHNE modu artık DÜŞMÜYOR (kullanıcı: "alt-tab yaptığımda f9'a
### basmış gibi scenesiz moda geçiyor, tekrar f9'a basarsam düzeliyor")

**Kök neden:** SAHNE bekçisi (ScWatchRecheck) kancayı 15 sn "sessiz" kalınca
pencere moduna düşürüyordu. Oyun ARKA PLANA geçince (alt-tab / minimize)
render döngüsü DURAR → kancaya kare gelmez → sessizlik NORMALDİ ama bekçi
bunu "arıza" sanıp formları pencere moduna taşıyordu.

**Düzeltme:** sessizlik düşüş sayılmadan ÖNCE oyun penceresi durumu denetlenir
(`IsIconic` + `GetForegroundWindow`): arka plandaysa sayaç tazelenir, SAHNE
KORUNUR — oyuna dönünce çizim kendiliğinden sürer (F9 GEREKMEZ). Pencere
moduna otomatik düşüş yalnız oyun ÖN PLANDAYSA ve kanca 15 sn gerçekten
sessizse (gerçek arıza) yapılır. Oyun penceresi yeniden doğarsa (tam ekran
geçişi) yeniden aranır.

### 2) "Forgot to call Render()/EndFrame()" doğrulama kutusu (imgui.cpp:10169)
### ARTIK İMKÂNSIZ (kullanıcının Abort/Retry/Ignore ekran görüntüsü)

**Kök neden:** çöküş kare ORTASINDA yakalanırsa (NewFrame açılmış, Render
çağrılamamış) ImGui bağlamında YARIM kare açık kalıyordu. Sahneye yeniden
girilince (F9) yeni NewFrame → ImGui doğrulaması patlıyordu.

**Düzeltme (çift kalkan):**
- `g_scFrameOpen` takibi: ScFrame girişinde önceki kare kapanmamışsa
  `ImGui::EndFrame()` ile KAPATILIR (doğrulama önlenir).
- Çöküş anında `ScCtxNuke()` (SEH korumalı): bağlam yıkılır; yeniden girişte
  TAZE bağlam açılır. Kilitleme sırası düzeltildi: nükleer yıkım → kanca in →
  pencere modu isteği → busy kilidi bırakılır (çift yıkım yarışı yok).

### 3) SNAPLINE HİZALAMA KILAVUZLARI — VS2019 tasarımcı davranışı (yeni özellik)

Kullanıcı: *"button1'i sürükleme modundayken yakınına sürüklediğimde, yakınsa
onunla AYNI HIZAYA koyuyor — x ekseninde ise x'e, y ekseninde ise y'ye
hizalıyor"* — WinForms/VS tasarımcısındaki mavi snapline kılavuzlarının aynısı:
- Sürüklenen grubun (tek/çoklu seçim) sol/sağ/merkez X ve üst/alt/merkez Y
  kenarları diğer nesnelerin aynı kenarlarına 6 px içindeyse YAPIŞIR +
  canlı MAVİ kılavuz çizgisi çizilir (çizgi iki nesneyi de kapsar).
- Form kenarları ve form merkezi de hedeftir (form boyunca uzanan çizgi).
- Izgara (grid) açıkken hizalama KAZANIR (VS davranışı); ALT basılıyken
  snapline geçici kapatılır (VS'deki gibi).

### 4) AUDIT: kancasız (Panel: VAR/YOK) DLL üretimi v8.6'dan beri DERLENEMİYORDU

v8.6'da eklenen SEH kurtarma bloğu + durum kalp atışı, SAHNE'ye özgü
sembolleri (`g_scFallReq`/`ScLog`/`ScWaitBusy`/...) koşulsuz kullanıyordu →
Panel: VAR/YOK DLL şablonu 7 derleme hatası veriyordu. v8.8'de bu bloklar
`__SCENESTAT__`/`__SCENERESCUE__` placeholder'ına alındı (yalnız SCENE
DLL'lerinde üretilir). Ayrıca: SceneShutdown'da oyun thread'i karede takılırsa
bağlam bilinçli BIRAKILIR (use-after-free yok); pencere modu düşüş bekleme
süreleri 500→2000 ms.

**Doğrulama:** mantık testleri 610 PASS / 0 FAIL (v8.8: 47 — snapline birim
+ alt-tab + yarım-kare + kancasız DLL); MinGW derleme matrisi 14/14
(x86+x64, dx8..dx12, kancasız+SCENE); snapline Wine E2E görsel+ölçüm
(kılavuz çizgisi kanıtı + ızgara kapalıyken 237→240 hizalama); MSVC SEH dalı
clang -D_MSC_VER=1930 i686 sözdizimi kanıtı. fw=15 imzası (eski projeler
açılınca şablon otomatik yenilenir).

## v8.7 — SAHNE FONT ÇÖKÜŞÜ KÖK-NEDEN DÜZELTMESİ: UnlockRect ABİ'si (Level parametresi)

Kullanıcı senaryosu: *"imgod_editor_x64.exe ile yaptığım imguim çökmedi ama hatalı açıldı —
formlar oyunda GÖRÜNMÜYOR; el yapımı zip ise çalışıyor"* + injector.log kanıtı:
`CRASH 0xC0000005 ip=d3d8.dll+0x2E6CD asama=font-kurulum`.

**Kök neden:** `IDirect3DTexture8::UnlockRect(UINT Level)` ABİ'si this+Level = 2
parametredir; sahne font kurulumu v8.4'ten beri YALNIZ `this` gönderiyordu.
x86 stdcall'da d3d8 `ret 8` yapar (biz 4 bayt itmişiz) → ESP +4 kayar VE d3d8
yığından ÇÖP Level okur → **d3d8.dll içinde erişim ihlali**. MSVC x86
Release (FPO + LTCG) derlemesinde ÖLÜMCÜL; GCC/EBP-çerçeveli derlemede
sessizce kapanan mayın (bu yüzden el yapımı MinGW DLL'i çalışıyordu!);
x64'te argümanlar register'dan geçtiği için görünmezdi.

**Düzeltme:** `UnlockRect(tex, 0)` — Level=0. Sahne yolu (ScEnsureFont)
düzeltildi; pencere modu dx8 yolu zaten doğruydu. Diğer 19 vtable çağrısı
tek tek denetlendi — başka eksik argüman yok. fw=14 imzası (eski projeler
açılınca şablon otomatik yenilenir). Doğrulama: v8.7 mantık testleri
(24/24), i686 makine kodu analizi, Wine D3D8 e2e (GCC+clang x64).

## v8.3 — DİYALOG Z-SIRASI DÜZELTMESİ: Derleme Merkezi artık formun ÜSTÜNDE ve TIKLANABİLİR

Kullanıcı hatası: *"derleme merkezi imgui editordeki formun arkasında kalıyor tıklanmıyo"*

**Kök neden:** canvas, tasarım formunu (Form1) her karede ImGui görüntü yığınının
EN ÖNÜNE taşıyordu (`BringWindowToDisplayFront` — form, canvas zeminini ve panelleri
örtmesin diye). Diyalog pencereleri (Derleme Merkezi, Kod Üret, Projelerim...) önceki
karelerde oluşturulduğu için `g.Windows` dizisinde formun ARKASINDA kalıyordu →
form diyaloğun ÜSTÜNE çiziliyor ve ImGui hit-test'i (önden-arkaya) tıklamaları
diyalog yerine FORMA veriyordu: panel görünüyordu ama tıklanamıyordu.

**Çözüm (iki katmanlı — çifte güvence):**
1. **canvas:** bir editör diyaloğu açıkken (`ui_editor::AnyDialogOpen()`) formu öne
   taşımayı ASKIYA alır (açık popup guard'ı ile aynı mantık).
2. **ui_editor:** kare sonunda AÇIK DİYALOĞU her durumda yığının en önüne geri taşır —
   kullanıcı forma tıklayıp odayı forma kapsa bile panel bir sonraki karede yeniden
   öne gelir. Pencere adları tek yerden tanımlı (`kDlgBuild/kDlgGen/...`) —
   `FindWindowByName` aramalarıyla birebir eşleşir.

**Kapsam:** Derleme Merkezi (v8.3) · Kod Üret — Ayarlar · Yeni Proje Olustur ·
Projelerim — Gecmis · Hakkında — tüm diyaloglar artık daima formun üstünde.
Combo açılır listeleri (popup) diyaloğun üstünlüğü korunur (popup guard).

**Kanıt (red/green e2e — `tests/run_v83_only.sh`, `test_v83_z.txt`):**
- RED (düzeltsiz derleme): `order=0` — panel formun arkasında; formun KAPLADIĞI
  bölgedeki x64 radyosuna gönderilen GERÇEK fare tıkı form tarafından yutuldu
  (`bit=x86` kaldı) — hatanın birebir yeniden üretimi.
- GREEN (v8.3): `order=1` (panel üstte, 2. ölçümde de) + tık panelE ulaştı
  (`bit=x64` döndü) + ekran görüntüsünde panel formun üstünde çizildi (görsel
  doğrulama). Ölçüm: form=(306,87) 430×460, panel=(446,193) 780×560,
  x64 radyo=(563,270) — formun İÇİNDE; tık yine de panelE gitti.
- Yeni selftest kancaları: `buildz` (z-sırası + dikdörtgen dökümü), `buildclick`
  (form-örtüşme bölgesindeki radyo düğümüne gerçek Win32 tık), `buildsel`.
- v8.2 regresyonu: 20/20 GEÇTİ (DERLE/TOPLU/MEGA/İPTAL/HATA akışları değişmedi).

## v8.2 — DERLEME MERKEZİ: editörden VS2019/MSBuild ile derleme (Derle / Toplu / Mega)

Kullanıcı talebi: *"imgui editorde derle ye basınca = vs2019 da derleyebilme, editorde
derleme biti (x64 , x86) ve derleme tipi (release , debug) olacak seçime göre derleyecek,
dx seçimi de olacak, toplu derle dersem x64 bit x32 bit release debug şeklinde derlicek,
mega derle ye basarsam tüm dx sürümlerinde tek tek hepsini ve toplu şeklinde."*

**Açılış:** araç çubuğu **Derle** düğmesi · menü *Proje → Derleme Merkezi (F8)*

1. **SEÇİMLER — Derleme Merkezi panelinde:**
   - **Bit:** `x64 (64-bit)` / `x86 (32-bit)` radio düğmeleri
   - **Tip:** `Release` / `Debug`
   - **DX:** DirectX 11 / 9 / 10 / 12 / OpenGL 3 combo'su (Üret diyaloğuyla AYNI ayar —
     tek kaynak; seçim üretilen projenin motorunu belirler)
   - Panel üstünde: bulunan **MSBuild yolu** (VS yılına göre: 2019 → 16.x) + *Yenile*,
     aktif proje bilgisi (ad + EXE/DLL hedefi + v141/v142/v143 araç takımı)
2. **DERLE** — seçili bit × tip × DX → **1 derleme**. Önce aktif proje otomatik
   senkronlanır (tasarım → kod), sonra MSBuild çalışır:
   `MSBuild.exe "<Ad>.sln" -p:Configuration=<tip> -p:Platform=<x64|x86> -m -v:m -nologo -nr:false`
3. **TOPLU DERLE (4)** — seçili DX için `Release|x64 · Release|x86 · Debug|x64 · Debug|x86`
4. **MEGA DERLE (5 DX × 4 = 20)** — TÜM DX sürümleri (DX11 → DX9 → DX10 → DX12 → OpenGL3),
   her DX için proje O backend ile yeniden üretilir + 4'lü toplu derleme. Bitince
   kullanıcının DX seçimine geri dönülüp proje son kez o seçimle tazelenir.
   - DLL modunda üretim DX'i sabitler (`imgui_impl_dx11` + `dllmain.cpp` — DLL kendi
     cihazını kurar) → mega derleme otomatik **4 işe iner** ve panel bunu bildirir.
5. **Kuyruk & izleme (thread YOK — kare-başı durum makinesi):**
   - MSBuild kendi sürecinde çalışır; çıktı borusundan **canlı log** (son ~40 satır) panele
     akar + `<proje>/build_logs/build_<dx>_<bit>_<tip>_<zaman>.log` dosyasına yazılır.
   - İş listesi: iş başına durum (`[OK]/[HATA]/[SENK]/[İPT]`), süre, hata/uyarı sayısı,
     **çıktı dosyası yolu** (MSBuild varsayılan OutDir çözümlenir: x64 → `<sln>\x64\<Cfg>\`,
     x86 → `<sln>\<Cfg>\`), ilerleme çubuğu, **İPTAL** düğmesi (msbuild süreci ölür,
     `-nr:false` sayesinde artık düğüm kalmaz).
   - Özet ayrıştırma TR/EN: *"3 Hata" / "2 Error(s)"* + satır içi `error C2065` sayacı.
6. **MSBuild keşfi:** vswhere → `<VS>\MSBuild\Current\Bin\MSBuild.exe` (VS2017 için
   `15.0\Bin`) → .NET Framework yedeği. VS yılı Üret/Yeni Proje'deki seçimle eşleşir.
7. **Selftest kancaları (e2e):** `buildset/buildone/buildtoplu/buildmega/buildwait/
   buildstate/buildresults/buildcancel/buildmsb/builddx` + `IMOD_FAKE_MSBUILD` ortam
   değişkeni (sahte MSBuild ile Wine altında uçtan uca doğrulama — TEST 18/19).
   - Sahte derleyiciye `IMOD_BUILD_OUT/CFG/PLAT/PRJ/DIR` ortam değişkenleri aktarılır;
     `Bin/fakebuild.cmd` örneklem olarak pakette gelir.

## v8.0 — PANEL: SCENE (SAHNE MODU) — SAHNE YÜKLEYİCİ

1. **Panel: SCENE nedir?**
   - DLL üretiminde üçüncü panel değeri: formlar OS penceresi olarak DEĞİL,
     doğrudan OYUNUN 3D SAHNESİNİN İÇİNDE çizilir (oyunun kendi cihazında).
   - Metin2 senaryosu: D3D8 (exe statik import — kesin kanıt), cihaz yolu
     `[exe+0x47EB34] = IDirect3DDevice8*` (probe v1.4 çıktısıyla aynı mantık).
2. **Sahne yükleyici nasıl çalışır?** (dllmain.cpp içinde, v8.0)
   - Cihaz doğana kadar 500 ms'de bir denenir (en fazla 20 sn — sonra pencere
     moduna düşer); kurulumda scene.log'a probe formatında satırlar yazılır:
     `Yüklü grafik DLL'leri`, `Oyun exe importu (KESİN kanıt)`,
     `[F] aday N: [exe+0x...] (komşu ms_lpd3: EVET)`,
     `İŞARETÇİ YOLU ... DOĞRULANDI`, `EndScene kancası AKTİF`.
   - Çizim: her EndScene'de — kaydet/düzenle/çiz/geri koy; D3D8 ve D3D9
     vtable'ları ABI'den okunur (mt2hook v2.2 stdcall dersi: this yığında).
   - F9: SAHNE ↔ DIŞARIDA; DX11 cihazı yalnız DIŞARIDA'da gerekir (tembel).
3. **Editör tarafı**
   - Panel düğmesi: DLL'de VAR → YOK → SCENE döngüsü (SCENE mor vurgulu);
     EXE'de VAR ↔ YOK (değişmedi). Forms.info: `PanelScene` (1/0).
   - Form kodu üretimi: `IMOD::g_app->Floating` çalışma anında sahne/pencere
     görünümünü değiştirir (F9 ile) — formlar iki görünümlü üretilir.

## v7.9 — F9 İLE PANEL VAR/YOK ÇALIŞMA ANINDA + ALT-TAB DÜZELTMESİ

1. **F9 hotkey — DLL'de yalnız ("çifte özellik")**
   - Araç çubuğundaki **Panel: VAR/YOK** düğmesi artık yalnız BAŞLANGIÇ modunu belirler;
     üretilen DLL'de oyun oynanırken **F9** ile iki mod arasında ANINDA geçilir.
   - **VAR → YOK**: tüm canlı form pencereleri konağından (oyun penceresi) KOPAR —
     `GWLP_HWNDPARENT=0` + `WS_EX_APPWINDOW` (görev çubuğu düğmesi geri) +
     `WS_SYSMENU|WS_MINIMIZEBOX`; pencere oyun penceresinin DIŞINA taşınabilir.
   - **YOK → VAR**: konak araması anında tetiklenir; bulunanca formlar KONAĞA
     bağlanır (owned, `WS_EX_APPWINDOW` temizlenir) ve istemci alanının İÇİNE
     çekilir — WM_MOVING/WM_SIZING/WM_WINDOWPOSCHANGING kelepçesi yeniden aktif.
   - `GetAsyncKeyState` kenar tetiklemeli (basılı tutunca tekrarlamaz); formlar
     INSERT ile gizliyken de çalışır (render döngüsünün erken çıkışından ÖNCE okunur).
   - Elle kontrol: `imod_mode()` (GetProcAddress) — F9 ile aynı iş.
   - EXE üretimi bu koddan ETKİLENMEZ (yalnız dllmain.cpp şablonunda vardır).
2. **Editör: alt-tab sonrası "seçili nesne tıkladığım yere ışınlanıyor" düzeltmesi**
   - Kök neden: tık anında silahlanan `s_dragBody`/`s_dragStart` yalnız
     `WM_LBUTTONUP` ile silahı düşer; alt-tab anında tuş basılıysa veya pencere
     DIŞINDA bırakılırsa bırakma olayı editöre ULAŞMAZ → odak dönüp tıklanınca
     eski `s_dragStart` ile dev delta üretilir → seçili nesne tıklanan yere taşınır.
   - Üç katman: (1) `WM_KILLFOCUS` → `canvas::CancelDrag()` (mesaj zamanında),
     (2) kare güvenliği — tuş basılı değilse ve bırakma olayı yoksa iptal,
     (3) sürükleme yalnız GEÇERLİ fare konumunda uygulanır (`IsMousePosValid`).
   - Selftest kancaları: `mousedown`/`mouseup`/`killfocus`/`setfocus`.

## v7.2 — KULLANICI HATA BİLDİRİMLERİNE KÖKLÜ ÇÖZÜM

Bildirilen: *"VS'de AC / Klasör / Tasarım / Yaz gözüküyo ama hangisine basarsam
basayım işlemiyo, 2 kere basınca VS açıyor... eski formu yüklemiyo... sln
Documents'ta kalıyor, imguidemo klasörünün içinde form bilgisi yok... VS'ye
bağlan deyince 2 tane Visual Studio açılıyor... etiketleri kapat'a basınca
çöküyor."*

1. **SATIR DÜĞMELERİ TEK TIKLA ÇALIŞIR (Selectable AllowOverlap)**
   - Eski tabloda satır `Selectable`'ı (SpanAllColumns) Eylemler sütunundaki
     düğmelerin ÜSTÜNDE kalıyordu → düğmeler İLK TIKTI yutuyordu; "2. tık" aslında
     satıra ÇİFT TIKTI (= VS'de aç). Artık `ImGuiSelectableFlags_AllowOverlap`.
2. **ÇİFT TIK = TAM AÇILIŞ — tasarım DA YÜKLENİR**
   - Eskiden çift tık yalnız VS açıyordu; editör "sıfır menü"de kalıyordu.
     Şimdi: Forms.info → editöre geri yüklenir + VS'de açılır + **SON PROJEYİ AÇ**
     düğmesi (welcome 2. bölüm) tek hamlede aynısını yapar.
3. **.sln PROJE KLASÖRÜNÜN İÇİNDE**
   - Yeni üretim: `<Konum>/<Ad>/<Ad>.sln` (eski: `<Konum>/<Ad>.sln` — klasörün
     dışı). Eski projeler ilk yazımda OTOMATİK GÖÇER: dışarıdaki bizim sln silinir,
     geçmiş kaydı güncellenir ("Documents'ta saçmalık" temizliği).
4. **ESKİ PROJE AÇILIŞI (Forms.info yoksa bile)**
   - Faz 2.30 davranışı: Forms.info yoksa boş tasarım açılır + proje AKTİF olur;
     senkron hemen Forms.info + Form1.info yazar (M2God Forms.info/FormN.info
     düzeni). "Tasarım" düğmesi de aynı davranır.
5. **ÇALIŞAN VS'YE BAĞLAN — YENİ ÖRNEK AÇILMAZ**
   - Faz 2.30 DoConnectInstance uyarlaması: çalışan devenv DOKUNULMAZ; sln'in
     projeleri çözülür (`ProjectsOfSolution`), birden çoksa LİSTEDEN seçilir,
     Forms.info yüklenir, proje geçmişe benimsenir (aktif senkron hedefi olur).
     `%USERPROFILE%\Documents/Desktop/Downloads` artık sln taramasında.
6. **ETİKETLERİ KAPAT ÇÖKMESİ DÜZELTİLDİ**
   - Araç çubuğu düğmesi tıklanınca `g_hideLabels` değişip PopStyleColor koşulu
     ters düşüyordu → 3 renk yığını boşaltılmıyordu → ImGui stil yığını dengesizliği
     → çökme. Push kararı düğmeden ÖNCE alınır, pop koşulsuz çağrılır.
7. **OTURUM OTOMATİK KAYDI ("editör formu kaydetmiyor" şikayeti)**
   - Aktif proje yokken tasarım değişince (~3 sn) `%APPDATA%\imgui_sdk\editor\
     session.imgod`a yazılır; çıkışta da bir kez yazılır. Welcome → 4) "Son
     oturumu geri yükle" ile kurtarılır.
8. **GİZLİ HATA: RemoveMissing aktifliği kaydırıyordu**
   - Geçmişten silinen kayıt s_active indeksini kaydırıp senkronu YANLIŞ projeye
     yazabiliyordu → artık aktif projenin kimliği (klasörü) korunur.

Testler: **17 Wine senaryosu / 130+ doğrulama** + mantık testleri
(v7: 53, v7.1: 47, v7.2: 41 doğrulama — Wine gerektirmez: `tests/run_logic_tests.sh`).

## v7.3 — FORMLAR ARASI GEÇİŞ (GotoForm / ShowForm / HideForm)

Kullanıcı sorusu: *"formlar arası geçiş nasıl yapıcam? button1'e ne yazayım?"*

1. **Global.h (IGOD SDK) — ada göre form yönetimi**
   - `FormBase::Name` ("Form1"...) — main.cpp her formu kaydederken atar.
   - `App::Find(name)` → forma işaretçi; `ShowForm(name)` açar; `HideForm(name)`
     kapatır; **`GotoForm(name)`** diğer TÜM formları kapatıp verilen formu açar
     (WinForms `this->Hide(); form2->Show();` ikilisinin tek satırlısı).
2. **main.cpp — fw=2 göçü**
   - MAIN-SIG'e `fw=2` eklendi: eski projelerde imza tutmaz → ilk "Yaz"da
     main.cpp bir kez yenilenir (Name kayıtları gelir); sonrası yine korunur.
   - Form kayıtları artık `form1.Name = "Form1"; app.Register(&form1);` biçiminde.
3. **Click işleyici taslağına ipucu**
   - Proje 2+ formluysa yeni üretilen `buttonX_Click` taslaklarına gerçek adlarla
     ipucu düşer: `// Form geçişi: IGOD::g_app->GotoForm("Form2");`
   - (Kullanıcının VAR olan gövdeleri her zamanki gibi DOKUNULMAZ.)
4. **Üretilen README'ye geçiş belgeleri** — GotoForm/ShowForm/HideForm/Find örnekleri.

Kullanım (mevcut eski projede, fw göçünden önce): `Hide();
IGOD::g_app->Forms[0]->Show();` da çalışır (ilk kayıtlı ikincil form); fw=2 göçünden
sonra temiz API: `IGOD::g_app->GotoForm("Form2");`

## v7.5 — PANEL ANLAMI DÜZELTİLDİ + ÇERÇEVESİZ FORM PENCERESİ

Kullanıcı düzeltmesi: *"panel olayını sen yanlış anlamışsın — panel VAR iken dışta
window olan (disindawindow); panel YOK iken imgui'nin dışında window OLMUYACAK,
pencere kenarı olmayacak, imgui form olacak, istediğim gibi ekranda
sürüklebilicem."*

1. **Yeni (doğru) anlam**
   - **Panel: VAR** (varsayılan): `IMOD — Uygulama` KONAK penceresi VAR — OS
     çerçevesi + başlık çubuğu; formlar panel İÇİNDE yüzen ImGui pencereleri.
     Paneli Windows çerçevesinden sürükler, formu da panel içinde taşırsın.
   - **Panel: YOK**: çerçeve YOK — derlenen uygulama AÇILIŞ FORMUNUN KENDİ
     penceresiyle masaüstünde açılır: `WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX`
     (+ `WS_EX_APPWINDOW` → görev çubuğunda düğmesi). İstemci alanı = formun
     TASARIM boyutu (960x696 tasarladıysan pencere 960x696).
2. **Sürükleme & boyutlandırma (yeni — WM_NCHITTEST)**
   - Formun ImGui başlık çubuğu şeridi `HTCAPTION` → pencereyi masaüstünde
     istediğin gibi sürüklersin (Aero snap dahil).
   - Kenarlar (6px) `HTLEFT/HTRIGHT/HTTOP/HTBOTTOM`, köşeler + sağ-alt 20px
     tutamak `HTBOTTOMRIGHT` → çerçevesiz de olsa boyutlandırma çalışır.
   - Sağ üstte küçük kırmızı **X** düğmesi (çerçevesiz pencerede OS kapatma
     yoktu) → WM_CLOSE ile temiz kapanış. Alt+F4 de çalışır.
   - `GotoForm/ShowForm` geçişinde pencere yeni formun tasarım boyutuna
     uyarlanır (`App::SyncHost` + `HostResizeCB`); görev çubuğu başlığı = form Text'i.
3. **Göç — eski projeler aynı modda kalır**
   - v7.4 `Forms.info`'daki `PanelApp` anahtarının anlamı TERSDİ (1 = kendi
     penceresi). v7.5 yüklerken TERSLENİR → projenin pencere modu DEĞİŞMEZ.
   - Yeni anahtar `PanelVar` (1 = VAR/konak). Anahtar yoksa varsayılan VAR.
   - main.cpp imzası fw=3 → fw=4: eski dosyalar otomatik yenilenir (işleyici
     gövdeleri her zamanki gibi korunur).
4. **Doğrulama**: her iki mod gerçek SDK ile MinGW'de derlendi + Wine/Xvfb
   altında görüntülendi (YOK: çerçevesiz + ImGui başlık şeridi + kırmızı X;
   VAR: çerçeveli konak + içinde yüzen form). Hit-test mantığı Wine altında
   10/10 (başlık=HTCAPTION, gövde=HTCLIENT, X alanı=HTCLIENT, kenar/köşeler,
   dışarısı=HTNOWHERE).

## v7.4 — IMOD + CloseForm + Panel + Açılış Formu + WYSIWYG Boyut

Kullanıcı talepleri: *"960x696 tasarladım ama exe 430x460 açılıyor" · "panel: yok/yok
olan yapı ekle, imgui kendi penceresinde açılır böylece" · "IGOD yerine IMOD koy" ·
"HideForm tam kapatmıyor — TextBox'a yazdığım yerinde duruyor, tam kapatan api var mı?" ·
"Find'ın kullanımını bilmiyorum — integer mi pointer mı?" · "açılışı başka formdan
başlatmak istiyorum" · "defaultta etiketler kapalı olsun"*

1. **WYSIWYG açılış boyutu (430x460 derdi bitti)**
   - Kök neden 1: `SetNextWindowSize(..., ImGuiCond_FirstUseEver)` + `imgui.ini` —
     ImGui ilk çalıştırmadan kalan pencere boyutunu dosyadan geri yükleyip tasarım
     boyutunu İHMAL ediyordu. Artık üretilen uygulamada `io.IniFilename = nullptr`
     (imgui.ini yok) → HER açılışta TASARIM boyutu.
   - Kök neden 2: form boyutu main.cpp imzasında değildi → boyut değişince eski
     boyut kalıyordu. İmzaya `sizes=` + `title=` eklendi.
2. **Panel: YOK / Panel: VAR düğmesi (araç çubuğu — Etiketler'in yanı)**
   - (**v7.5'te anlamı DÜZELTİLDİ** — bkz. yukarıdaki v7.5 bölümü)
   - **VAR** (v7.5 varsayılanı): formlar `IMOD — Uygulama` konak penceresi
     içinde YÜZEN ImGui pencereleridir (yan yana açılabilir).
   - **YOK**: çerçeve yok — form KENDİ çerçevesiz penceresiyle masaüstünde
     (tasarım boyutunda, ImGui başlık çubuğundan sürüklenir, X düğmeli).
   - Ayar `Forms.info`'da (`PanelVar`; eski `PanelApp` göçte terslenir) — projeye özgü, kalıcı.
3. **Açılış formu işaretleme**
   - Form listesinde SATIRA SAĞ TIK → "Açılış formu yap (★)" (veya "Açılış Yap"
     düğmesi). Açılış formu ★ ile işaretlenir; derlenince uygulama İLK o formu
     açar; pencere boyutu/başlığı da o formdan gelir. `Forms.info`'da (`Startup`)
     kalıcı; form silinirse ilk forma, yeniden adlandırılırsa isim takip eder.
4. **IGOD → IMOD (API adı)**
   - Üretilen kodun ad alanı artık `IMOD` (`IMOD::g_app->GotoForm(...)`).
   - Eski kodunuz bozulmasın diye `namespace IGOD = IMOD;` alias'ı Global.h'de —
     `IGOD::g_app->...` yazan eski işleyici gövdeleri derlenmeye devam eder.
   - Pencere başlığı `IMOD — Uygulama`, pencere sınıfı `IMODApp`.
5. **CloseForm — TAM kapatma (kullanıcı: "TextBox'a yazdığım yerinde duruyor")**
   - `HideForm` yalnız GİZLER (state hatırlanır — bilinçli tasarım).
   - `IMOD::g_app->CloseForm("Form2")` formu TAM kapatır: `FormBase::Close()`
     gizler + `Reset()` çağırır. Üretilen her forma artık `Reset()` gövdesi gelir —
     TÜM kontroller tasarım değerine döner (TextBox yazısı silinir, ComboBox seçimi
     sıfırlanır, Timer sayacı temizlenir), `OnLoad` yeniden çalışır. Tekrar
     `ShowForm/GotoForm` ile açılınca form İLK GÜNKÜ haliyle doğar.
6. **Find(name) kullanımı — İŞARETÇİ döner (integer DEĞİL)**
   ```cpp
   Form2* f2 = (Form2*)IMOD::g_app->Find("Form2");   // FormBase* → kendi tipine çevir
   if (f2) {
       f2->textBox1.Value = u8"Form1'den mesaj";  // Form2'deki TextBox'a yaz
       f2->textBox1.InitBuf = false;              // yazı anında yansısın
       f2->button1_Click();                       // Form2'nin olayını çağır
   }
   ```
   - Artık `Form1.cpp` otomatik `#include "Form2.h"` içerir → yukarıdaki çevrim
     ek include istemez.
7. **Etiketler varsayılan GİZLİ** — açılışta "Etiketler: GİZLİ" (kullanıcı talebi);
   araç çubuğundan tek tıkla açılır. Üretilen kod da buna göre etiketsizdir.
8. **fw=3 göçü** — eski main.cpp (fw=2 veya fw'siz) ilk senkronda bir kez yenilenir
   (IMOD + Panel + açılış formu + HostResizeCB gelir); kullanıcı düzenleri ve
   işleyici gövdeleri her zamanki gibi KORUNUR. `Reset`/`Render` editörün
   sahipliğindedir (gövde korunmaz, her üretimde yenilenir — Reset çift tanım
   hatası da giderildi).
