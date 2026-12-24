# IMGUI GOD SSS TIER — UI Editör + VS2019 Proje Oluşturucu (v7)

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
- Kaynak modüller: `imgod json catalog model forms theme vsint sdkint projmgr codegen
  ui_editor canvas props objstyle editor_main` (v7 yenileri: **sdkint**, **projmgr**)

## Test paketi
`cd tests && ./run_tests.sh` (Wine + Xvfb altında; **15 senaryo / 106 doğrulama — hepsi PASS**)
- TEST 15 (v7): SDK otomatik kurulumu, VS2019+VS2022 üretimi, `$(ImGuiSdkRoot)` include/lib
  yolları, filters, Forms.info, kopya-olmayan referans modu, geçmiş JSON'u ve üretilen
  projenin **MinGW ile SDK'dan derlenip çalışması** (exe Wine altında ekran görüntüsüyle doğrulandı).
- Ayrıca taşınabilir mantık testi: `tests/test_v7_logic.cpp` (51 doğrulama — sdkint/projmgr/
  codegen SDK modu; Linux'ta g++ ile derlenir, Wine gerektirmez).

## Dosyalar
```
src/sdkint.{h,cpp}    ImGui SDK yöneticisi (%APPDATA%\imgui_sdk kurulum/sorgu/bat)
src/projmgr.{h,cpp}   Proje Yöneticisi (oluşturma + geçmiş + VS açma + tasarım yaz/oku)
src/vsint.{h,cpp}     +vswhere keşfi (2017/2019/2022) + devenv başlatma + yedek yollar
src/codegen.cpp       SDK-referanslı .vcxproj/.filters/.sln (v141/v142/v143) + %s güvenli metin
src/ui_editor.cpp     Başlangıç ekranı v7 (yeni proje + Projelerim) + Proje menüsü + F7/Ctrl+Shift+N/P
imgui/                Resmî Dear ImGui 1.91.8 (çekirdek + TÜM backend'ler — SDK kurulum kaynağı)
tests/                15 Wine senaryosu + test_v7_logic.cpp + make_sdk.cpp (imgui_sdk.zip üretici)
```

## Sürüm notları
- v7: proje oluşturucu + geçmiş + imgui_sdk referans modu (bu dosya)
- v6: TextBox dikey boyut, groupbox reparent/kırpma, etiket gizleme (önceki README'ler zip içinde)

## v7.1 — YENİ: OTOMATİK SENKRON + ÇİFT TIK → İŞLEYİCİYE GİT + GÖVDE KORUMA

Kullanıcı talebi: *"button ve combobox ekledim, derledim, VS projesinde yoktu...
çift tıkladım, VS'de button1_click şeklinde kullanmadı... senkron olayı yok mu?"*
(M2GodWin32 Faz 2.30 referans davranışıyla.)

1. **OTOMATİK SENKRON (designsync ruhu)**
   - Aktif proje: üretince/yükleyince otomatik bağlanır (`projmgr::ActiveProject`).
   - Tasarım değiştikçe ~1 sn sonra Forms.info + kod **kendiliğinden** projeye yazılır —
     Ctrl+S gerekmez. Durum çubuğu: `Senkron: <Ad> [OK] <zaman> — <n> form, <m> nesne`.
   - write-if-different: içerik aynıysa dosyaya dokunulmaz (VS sormaz).
2. **ÇİFT TIK AKIŞI (EnsureHandlerAndGoto — Faz 2.30 birebir)**
   - Canvas'ta nesneye çift tık → varsayılan olay (Button→Click, Combo→SelectionChanged);
     boş alan → Form_Load; Olay panelindeki satıra çift tık → aynı akış.
   - İşleyici garantilenir → anında senkron → satır bulunur → **VS'de dosya açılır +
     Edit.GoTo ile button1_Click gövdesine atlanır** (ROT/DTE otomasyonu; VS kapalıysa
     açılır; DTE yoksa devenv /edit + Ctrl+G tuş enjeksiyonu).
3. **GÖVDE KORUMA**
   - Senkron yalnız Render bloklarını yeniler; `button1_Click` gövdeniz + OnLoad +
     main.cpp (imza değişmedikçe) ASLA ezilmez. Silinen nesnenin gövdesi + prototipi kalır.

Testler: TEST 1-16 / **112 doğrulama PASS** (Wine + gerçek derleme) +
`tests/test_v71_sync.cpp` **47 mantık testi** (gövde koruma, otomatik senkron zamanı,
yetim gövde, main.cpp imzası, satır bulma, uçtan uca kullanıcı senaryosu).
