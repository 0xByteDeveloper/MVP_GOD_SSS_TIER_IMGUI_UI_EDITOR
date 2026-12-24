// ============================================================================
//  test_v74_logic.cpp — v7.4 mantık testleri (taşınabilir — Wine gerektirmez)
//  Kullanıcı senaryoları:
//    "960x696 tasarladım, exe 430x460 açılıyor"          → B/C/H (WYSIWYG boyut)
//    "panel: yok tıklayınca panel:var olan yapı ekle"    → C (Panel: VAR modu)
//    "IGOD yerine IMOD koy"                              → A/G (ad + eski ad alias)
//    "HideForm tam kapatmıyor, tam kapatan api var mı?"  → A/E (CloseForm + Reset)
//    "başka formdan başlamak istiyorum"                   → D (açılış formu)
//    "defaultta etiketler kapalı olsun"                  → F
//  Çalıştır: ./run_logic_tests.sh
// ============================================================================
#include "../src/imgod.h"
#include "../src/sdkint.h"
#include "../src/projmgr.h"
#include "../src/vsint.h"
#include "../src/codegen.h"
#include "../src/forms.h"
#include "../src/model.h"
#include "../src/catalog.h"
#include <cstdio>
#include <cstdlib>
#include <sys/stat.h>

static int g_pass = 0, g_fail = 0;
#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; printf("  [PASS] %s\n", msg); } \
    else      { g_fail++; printf("  [FAIL] %s  (%s:%d)\n", msg, __FILE__, __LINE__); } \
} while (0)

static bool Exists(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0; }
static std::string Slurp(const std::string& p) {
    std::string s; ReadFileTextA(p, s); return s;
}
static bool Contains(const std::string& hay, const std::string& needle) {
    return hay.find(needle) != std::string::npos;
}
static int CountOf(const std::string& hay, const std::string& needle) {
    int n = 0; size_t p = 0;
    while ((p = hay.find(needle, p)) != std::string::npos) { n++; p += needle.size(); }
    return n;
}
static void MakeFakeEditorSdk(const std::string& dir) {
    MkDirsA(dir);
    MkDirsA(JoinPathA(dir, "backends"));
    WriteFileTextA(JoinPathA(dir, "imgui.h"), "#pragma once\n#define IMGUI_VERSION \"1.91.8\"\n");
    WriteFileTextA(JoinPathA(dir, "imgui.cpp"), "// imgui\n");
    WriteFileTextA(JoinPathA(dir, "imgui_draw.cpp"), "// draw\n");
    WriteFileTextA(JoinPathA(dir, "imgui_tables.cpp"), "// tables\n");
    WriteFileTextA(JoinPathA(dir, "imgui_widgets.cpp"), "// widgets\n");
    WriteFileTextA(JoinPathA(dir, "imgui_demo.cpp"), "// demo\n");
    WriteFileTextA(JoinPathA(dir, "imconfig.h"), "#pragma once\n");
    WriteFileTextA(JoinPathA(dir, "imgui_internal.h"), "#pragma once\n");
    WriteFileTextA(JoinPathA(dir, "imstb_rectpack.h"), "#pragma once\n");
    WriteFileTextA(JoinPathA(dir, "imstb_textedit.h"), "#pragma once\n");
    WriteFileTextA(JoinPathA(dir, "imstb_truetype.h"), "#pragma once\n");
    WriteFileTextA(JoinPathA(dir, "backends/imgui_impl_win32.h"), "#pragma once\n");
    WriteFileTextA(JoinPathA(dir, "backends/imgui_impl_win32.cpp"), "// win32\n");
    WriteFileTextA(JoinPathA(dir, "backends/imgui_impl_dx9.h"), "#pragma once\n");
    WriteFileTextA(JoinPathA(dir, "backends/imgui_impl_dx9.cpp"), "// dx9\n");
    WriteFileTextA(JoinPathA(dir, "backends/imgui_impl_dx10.h"), "#pragma once\n");
    WriteFileTextA(JoinPathA(dir, "backends/imgui_impl_dx10.cpp"), "// dx10\n");
    WriteFileTextA(JoinPathA(dir, "backends/imgui_impl_dx11.h"), "#pragma once\n");
    WriteFileTextA(JoinPathA(dir, "backends/imgui_impl_dx11.cpp"), "// dx11\n");
    WriteFileTextA(JoinPathA(dir, "backends/imgui_impl_dx12.h"), "#pragma once\n");
    WriteFileTextA(JoinPathA(dir, "backends/imgui_impl_dx12.cpp"), "// dx12\n");
    WriteFileTextA(JoinPathA(dir, "backends/imgui_impl_opengl3.h"), "#pragma once\n");
    WriteFileTextA(JoinPathA(dir, "backends/imgui_impl_opengl3.cpp"), "// opengl3\n");
}

int main() {
    printf("=== v7.4 MANTIK TESTLERI ===\n");

    std::string tmp = "/tmp/v74test";
    system(("rm -rf " + tmp).c_str());
    MkDirsA(tmp);
    std::string fakeAppdata = JoinPathA(tmp, "Roaming");
    MkDirsA(fakeAppdata);
    setenv("APPDATA", fakeAppdata.c_str(), 1);

    g_catalog.LoadBuiltin();
    forms::Init();
    MakeFakeEditorSdk(JoinPathA(tmp, "fakesdk"));

    std::string projFolder = JoinPathA(tmp, "V74Projeler");
    MkDirsA(projFolder);

    // proje: Form1 (button) + Form2 (button) — kullanıcının ImguimDemo senaryosu
    projmgr::CreateParams p;
    p.name = "BoyutProje";
    p.folder = projFolder;
    p.vsYear = 2019;
    p.backend = 0;
    p.themeId = 0;
    p.openAfter = false;
    std::string err;
    CHECK(projmgr::CreateProject(p, &err), ("CreateProject ok" + (err.empty() ? "" : " err=" + err)).c_str());
    std::string pd = JoinPathA(projFolder, "BoyutProje");

    // Kullanıcının senaryosu: Form1'i 960x696 yaptı ("960x696 olmasına rağmen...")
    g_model.formW = 960; g_model.formH = 696;
    g_model.formProps["ClientSize"] = "960, 696";
    g_model.Add("Button", 104, 160);
    forms::NewForm("Form2");
    forms::SwitchTo(0);   // Form1 aktif
    CHECK(forms::Count() == 2, "Form1 (960x696) + Form2 hazır");
    std::string st, er;
    CHECK(projmgr::SyncActiveProject(&st, &er), "senkron #1 ok");

    // ------------------------------------------------------------------
    printf("-- A) Global.h: IMOD adı + IGOD alias + CloseForm/Reset API --\n");
    {
        std::string g = Slurp(JoinPathA(pd, "Global.h"));
        CHECK(Contains(g, "namespace IMOD {"), "ana ad alanı IMOD");
        CHECK(Contains(g, "namespace IGOD = IMOD;"), "eski ad IGOD alias — eski kod derlenir");
        CHECK(Contains(g, "void CloseForm(const char* name)"), "App::CloseForm (tam kapatma) var");
        CHECK(Contains(g, "virtual void Reset() {}"), "FormBase::Reset() sanal var");
        CHECK(Contains(g, "void Close()"), "FormBase::Close() (gizle+Reset) var");
        CHECK(Contains(g, "int DesignW = 430, DesignH = 460"), "DesignW/DesignH (tasarım boyutu) var");
        CHECK(Contains(g, "void (*HostFrame)(FormBase* f, float dtSec)"), "App::HostFrame (v7.6 kendi penceresi) var");
        CHECK(Contains(g, "if (HostFrame) { HostFrame(f, dtSec); continue; }"), "Frame — HostFrame yolu var");
        CHECK(!Contains(g, "SyncHost"), "v7.6: SyncHost kalıntısı yok (boyut kayması hatası gitti)");
        CHECK(Contains(g, "inline void ApplyGodOpsTheme()"), "tema gövdeleri inline (bağlayıcı hatası yok)");
        CHECK(Contains(g, "IMOD::g_app->CloseForm"), "Global.h kullanım örneği CloseForm içerir");
    }

    // ------------------------------------------------------------------
    printf("-- B) main.cpp: IMOD + TASARIM boyutu + imgui.ini yok --\n");
    {
        std::string m = Slurp(JoinPathA(pd, "main.cpp"));
        CHECK(Contains(m, "IMOD::App app;"), "main.cpp IMOD kullanır");
        CHECK(Contains(m, "app.HostFrame = g_ownWin ? HostFrameCB : nullptr;"), "varsayılan Panel: VAR (HostFrame=nullptr)");
        CHECK(Contains(m, "io.IniFilename = nullptr;"), "imgui.ini YOK — her açılışta tasarım boyutu");
        CHECK(Contains(m, "static void HostFrameCB(IMOD::FormBase* f, float dt)"), "HostFrameCB tanımlı (form başına pencere)");
        CHECK(Contains(m, "AdjustWindowRect(&appRect"), "pencere istemci alanı hesaplanır");
        CHECK(Contains(m, "RECT appRect = { 0, 0, 1280, 800 };"), "Panel:VAR → 1280x800 konak penceresi");
        CHECK(Contains(m, "form1.DesignW = 960;"), "form1.DesignW = 960 (tasarım)");
        CHECK(Contains(m, "form1.DesignH = 696;"), "form1.DesignH = 696");
        CHECK(Contains(m, "form1.Title = u8\"Form1\""), "form1.Title (Panel:VAR başlığı)");
        CHECK(Contains(m, " fw=13"), "imza fw=12 (v7.6 kendi penceresi)");
        CHECK(Contains(m, " panel=1"), "imzada panel durumu (VAR=1)");
        CHECK(Contains(m, " startup=Form1"), "imzada açılış formu");
        CHECK(Contains(m, "L\"IMOD \xe2\x80\x94 Uygulama\""), "pencere başlığı 'IMOD — Uygulama'");
        std::string f1 = Slurp(JoinPathA(pd, "Form1.cpp"));
        CHECK(Contains(f1, "ImGui::SetNextWindowSize(ImVec2(960, 696), ImGuiCond_FirstUseEver);"),
              "Panel:VAR — form ImGui penceresi TASARIM boyutunda (960x696)");
    }

    // ------------------------------------------------------------------
    printf("-- C) Panel: YOK — çerçeve YOK: formun KENDİ çerçevesiz penceresi --\n");
    {
        forms::SetPanelApp(false);
        g_modelDirty = true;
        std::string st2, er2;
        CHECK(projmgr::SyncActiveProject(&st2, &er2), "senkron #2 (Panel: YOK) ok");
        std::string m = Slurp(JoinPathA(pd, "main.cpp"));
        CHECK(Contains(m, "app.HostFrame = g_ownWin ? HostFrameCB : nullptr;"), "HostFrame bağlı (her form kendi penceresinde)");
        // v7.6 form başına pencere altyapısı:
        CHECK(Contains(m, "struct FormHost"), "FormHost (form başına pencere kaydı)");
        CHECK(Contains(m, "static FormHost* HostEnsure(IMOD::FormBase* f)"), "HostEnsure — pencere yoksa AÇAR");
        CHECK(Contains(m, "CreateWindowExW(WS_EX_APPWINDOW, g_wcName"), "form penceresi WS_EX_APPWINDOW");
        CHECK(Contains(m, "case WM_CLOSE:"), "WM_CLOSE — formu kapatmak = o formu TAM kapatmak");
        CHECK(Contains(m, "hh->form->Close();"), "WM_CLOSE → FormBase::Close (durum sıfırlanır)");
        CHECK(Contains(m, "case WM_NCHITTEST:"), "WM_NCHITTEST sürükleme desteği");
        CHECK(Contains(m, "return HTCAPTION;"), "başlık şeridi = HTCAPTION (sürükle)");
        CHECK(Contains(m, "return HTBOTTOMRIGHT;"), "sağ-alt köşe = boyutlandırma");
        CHECK(!Contains(m, "##imod_kapat"), "v7.6: dev KIRMIZI X overlay YOK (yerine ImGui küçük X)");
        std::string f1 = Slurp(JoinPathA(pd, "Form1.cpp"));
        CHECK(Contains(f1, "ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);"),
              "Panel:YOK — form pencere MÜŞTERİ alanını doldurur");
        CHECK(Contains(f1, "bool _open = true;"), "küçük X için p_open değişkeni");
        CHECK(Contains(f1, ", &_open,"), "Begin p_open ile — ImGui KÜÇÜK standart X düğmesi");
        CHECK(Contains(f1, "CloseForm(\"Form1\");"), "X → CloseForm (TAM kapatma, durum sıfırlanır)");
        CHECK(!Contains(f1, "ImGuiWindowFlags_NoTitleBar"),
              "Panel:YOK — ImGui başlık çubuğu VAR (sürükleme tutamacı)");
        CHECK(Contains(f1, "ImGuiWindowFlags_NoMove"),
              "Panel:YOK — ImGui içi taşıma kapalı (pencereyi OS sürükler)");
        CHECK(!Contains(f1, "ImGuiCond_FirstUseEver"),
              "Panel:YOK — FirstUseEver küçük pencere kalıntısı yok");
        std::string fi = Slurp(JoinPathA(pd, "Forms.info"));
        CHECK(Contains(fi, "\"PanelVar\""), "Forms.info'da PanelVar kalıcı");
        CHECK(!Contains(fi, "\"PanelApp\""), "eski PanelApp anahtarı YAZILMAZ");
    }

    // ------------------------------------------------------------------
    printf("-- H) Panel: VAR'a dönüş — konak pencere geri gelir --\n");
    {
        forms::SetPanelApp(true);
        g_modelDirty = true;
        std::string st2, er2;
        CHECK(projmgr::SyncActiveProject(&st2, &er2), "senkron #3 (Panel: VAR) ok");
        std::string m = Slurp(JoinPathA(pd, "main.cpp"));
        CHECK(Contains(m, " fw=13"), "imza fw=13 (yeni çerçeve sürümü)");
        CHECK(Contains(m, "RECT appRect = { 0, 0, 1280, 800 };"), "konak pencere 1280x800");
        std::string f1 = Slurp(JoinPathA(pd, "Form1.cpp"));
        CHECK(Contains(f1, "ImGuiCond_FirstUseEver"), "Panel:VAR — yüzen pencere boyutu FirstUseEver");
    }

    // ------------------------------------------------------------------
    printf("-- D) Açılış formu: Form2 işaretlenir --\n");
    {
        forms::SetStartupForm("Form2");
        CHECK(forms::StartupIndex() == 1, "StartupIndex = 1 (Form2)");
        g_modelDirty = true;
        std::string st2, er2;
        CHECK(projmgr::SyncActiveProject(&st2, &er2), "senkron #4 (açılış: Form2) ok");
        std::string m = Slurp(JoinPathA(pd, "main.cpp"));
        CHECK(Contains(m, " startup=Form2"), "imza startup=Form2");
        CHECK(Contains(m, "Form2 form2;"), "Form2 açılış bloğunda");
        CHECK(Contains(m, "form2.DesignW = "), "form2.DesignW atandı");
        CHECK(Contains(m, "form2.Title = u8\"Form2\""), "form2.Title atandı");
        CHECK(Contains(m, "app.Register(&form2);"), "form2 kayıtlı");
        CHECK(Contains(m, "form2.Show();"), "form2.Show — DERLENİNCE İLK Form2 AÇILIR");
        CHECK(Contains(m, "app.Register(&form1);"), "form1 de kayıtlı (diğer form)");
        CHECK(CountOf(m, "app.Register(&form2);") == 1, "form2 ÇİFT kayıt yok (tam 1 kez)");
        CHECK(Contains(m, "#include \"Form2.h\""), "Form2.h dahil");
        CHECK(Contains(m, "#include \"Form1.h\""), "Form1.h dahil");
        std::string fi = Slurp(JoinPathA(pd, "Forms.info"));
        CHECK(Contains(fi, "\"Startup\""), "Forms.info'da Startup kalıcı");
        CHECK(Contains(fi, "Form2"), "Startup = Form2 yazıldı");
    }

    // ------------------------------------------------------------------
    printf("-- E) CloseForm: Reset() gövdesi tasarım değerlerini yazar --\n");
    {
        // Form1'e TextBox ekle → Reset gövdesi Value + InitBuf sıfırlamalı
        g_model.Add("TextBox", 40, 60);
        g_modelDirty = true;
        std::string st2, er2;
        CHECK(projmgr::SyncActiveProject(&st2, &er2), "senkron #5 (TextBox) ok");
        std::string f1 = Slurp(JoinPathA(pd, "Form1.cpp"));
        CHECK(Contains(f1, "void Form1::Reset() {"), "Form1::Reset() gövdesi üretilir");
        // gövde tasarım değerlerini geri yazar:
        size_t rb = f1.find("void Form1::Reset() {");
        std::string rbody = (rb == std::string::npos) ? "" : f1.substr(rb, 800);
        CHECK(Contains(rbody, "textBox1.Value = "), "Reset: textBox1.Value tasarım değerine döner");
        CHECK(Contains(rbody, "textBox1.InitBuf = false;"), "Reset: buffer tazelenir (yazı anında silinir)");
        CHECK(Contains(rbody, "textBox1.Text = "), "Reset: etiket/özellik bağları da döner");
        std::string h1 = Slurp(JoinPathA(pd, "Form1.h"));
        CHECK(Contains(h1, "void Reset() override;"), "Form1.h: Reset override bildirimi");
        CHECK(Contains(h1, "IMOD::FormBase"), "Form1.h: IMOD::FormBase tabanı");
        CHECK(Contains(h1, "IMOD::InputText textBox1;"), "Form1.h: IMOD adıyla TextBox decl");
        // Timer'lar Reset'te TEKRAR kayıtlanmaz (çift tik önlemi):
        CHECK(!Contains(rbody, "Timers.push_back"), "Reset'te Timers.push_back YOK (çift tik önlenir)");
    }

    // ------------------------------------------------------------------
    printf("-- F) Etiketler varsayılan GİZLİ --\n");
    {
        CHECK(g_hideLabels == true, "g_hideLabels varsayılan true (kullanıcı talebi)");
    }

    // ------------------------------------------------------------------
    printf("-- G) Kalıcılık: Forms.info yeniden yüklenince ayarlar döner --\n");
    {
        CHECK(forms::LoadFolderProject(JoinPathA(pd, "Forms.info")), "Forms.info yeniden yüklendi");
        CHECK(forms::StartupForm() == "Form2", "açılış formu Form2 HATIRLANDI");
        CHECK(forms::StartupIndex() == 1, "StartupIndex yine 1");
        CHECK(forms::PanelApp() == true, "Panel: VAR HATIRLANDI (C'de YOK yapıldı, H'de VAR'a dönüldü)");
        CHECK(forms::Count() == 2, "iki form geri yüklendi");
    }

    // ------------------------------------------------------------------
    printf("-- I) Göç: eski v7.4 'PanelApp' anahtarı TERSLENEREK okunur --\n");
    {
        std::string oldFi = JoinPathA(tmp, "EskiV74.info");
        auto writeOld = [&](const char* panelKey) {
            std::string js = "{\n  \"format\": \"imgod-folder\",\n  \"FormCount\": 1,\n  \"Active\": 0,\n"
                             "  \"Names\": [ \"Form1\" ]";
            if (panelKey) js += std::string(",\n  ") + panelKey;
            js += "\n}\n";
            WriteFileTextA(oldFi, js);
        };
        writeOld("\"PanelApp\": 1");   // v7.4'te 1 = form kendi penceresinde
        CHECK(forms::LoadFolderProject(oldFi), "eski Forms.info (PanelApp=1) yüklendi");
        CHECK(forms::PanelApp() == false, "PanelApp=1 (eski: kendi penceresi) → Panel: YOK geldi");
        writeOld("\"PanelApp\": 0");   // v7.4'te 0 = konak pencere
        CHECK(forms::LoadFolderProject(oldFi), "eski Forms.info (PanelApp=0) yüklendi");
        CHECK(forms::PanelApp() == true, "PanelApp=0 (eski: konak) → Panel: VAR geldi");
        writeOld(nullptr);              // hiç anahtar yok (v7.3 ve öncesi)
        CHECK(forms::LoadFolderProject(oldFi), "eski Forms.info (anahtar yok) yüklendi");
        CHECK(forms::PanelApp() == true, "anahtar yok → varsayılan Panel: VAR (konak)");
        writeOld("\"PanelVar\": 0");  // v7.5 yeni anahtar — olduğu gibi okunur
        CHECK(forms::LoadFolderProject(oldFi), "yeni Forms.info (PanelVar=0) yüklendi");
        CHECK(forms::PanelApp() == false, "PanelVar=0 → Panel: YOK (terslenmez)");
    }

    printf("\n=== SONUC: %d PASS / %d FAIL ===\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
