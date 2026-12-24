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
