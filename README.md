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
src/projmgr.{h,cpp}   Proje Yöneticisi (oluşturma + geçmiş + VS açma + tasarım yaz/oku + oturum kaydı)
src/vsint.{h,cpp}     +vswhere keşfi (2017/2019/2022) + devenv başlatma + ProjectsOfSolution
src/codegen.cpp       SDK-referanslı .vcxproj/.filters/.sln (v141/v142/v143) + %s güvenli metin
src/ui_editor.cpp     Başlangıç ekranı v7 (yeni proje + Projelerim) + Proje menüsü + F7/Ctrl+Shift+N/P
imgui/                Resmî Dear ImGui 1.91.8 (çekirdek + TÜM backend'ler — SDK kurulum kaynağı)
tests/                17 Wine senaryosu + mantık testleri (v7/v7.1/v7.2/v7.3) + make_sdk.cpp
                      test_v73_logic.cpp: form geçişi API + fw göçü/koruma (38 doğrulama)
                      test_v73_e2e.cpp / test_v73_migrate.cpp: gerçek SDK + gerçek proje
                      ile uçtan uca üretim + MinGW derlemesi (bağımsız çalıştırılır)
```

## Sürüm notları
- v7.3: formlar arası geçiş API'si (GotoForm/ShowForm/HideForm/Find + FormBase::Name),
  main.cpp fw=2 göçü, Click işleyici ipucu, üretilen README'ye geçiş belgeleri
- v7.2: satır düğmeleri tek tık, .sln klasör içine, eski proje göçü + tasarım yükleme,
  çalışan VS'ye bağlanma (yeni örnek açılmaz), etiket düğmesi çökmesi, oturum kaydı
- v7.1: otomatik senkron + çift tık → işleyiciye git + gövde koruma
- v7: proje oluşturucu + geçmiş + imgui_sdk referans modu
- v6: TextBox dikey boyut, groupbox reparent/kırpma, etiket gizleme (önceki README'ler zip içinde)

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
