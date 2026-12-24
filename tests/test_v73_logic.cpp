// ============================================================================
//  test_v73_logic.cpp — v7.3 mantık testleri (taşınabilir — Wine gerektirmez)
//  Kullanıcı senaryosu:
//    "formlar arası geçiş nasıl yapıcam? button1'e ne yazayım?"
//    A) Global.h API: FormBase::Name + App::Find/ShowForm/HideForm/GotoForm
//    B) main.cpp: her form Name ile kayıtlı + fw=13 imzası + GotoForm ipucu
//    C) Click taslağına gerçek form adıyla geçiş ipucu düşer
//    D) fw GÖÇÜ: eski main.cpp (fw'siz imza) → ilk Yaz'da yenilenir (Name gelir)
//    E) fw KORUMA: fw=13 eşleşirse main.cpp kullanıcı düzeniyle DOKUNULMAZ
//    F) gövde koruma: VAR olan button1_Click gövdesi durur, ipucu sızamaz
//  Çalıştır: ./run_logic_tests.sh (veya g++ -std=c++17 -Isrc -Iimgui ...)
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
    printf("=== v7.3 MANTIK TESTLERI ===\n");

    // ---- ortam: APPDATA → sahte kök ----
    std::string tmp = "/tmp/v73test";
    system(("rm -rf " + tmp).c_str());
    MkDirsA(tmp);
    std::string fakeAppdata = JoinPathA(tmp, "Roaming");
    MkDirsA(fakeAppdata);
    setenv("APPDATA", fakeAppdata.c_str(), 1);

    g_catalog.LoadBuiltin();
    forms::Init();
    MakeFakeEditorSdk(JoinPathA(tmp, "fakesdk"));

    std::string projFolder = JoinPathA(tmp, "V73Projeler");
    MkDirsA(projFolder);

    // proje: Form1 + (sonra) Form2 — kullanıcının ImguimDemo senaryosu
    projmgr::CreateParams p;
    p.name = "GecisProje";
    p.folder = projFolder;
    p.vsYear = 2019;
    p.backend = 0;
    p.themeId = 0;
    p.openAfter = false;
    std::string err;
    CHECK(projmgr::CreateProject(p, &err), ("CreateProject ok" + (err.empty() ? "" : " err=" + err)).c_str());
    std::string pd = JoinPathA(projFolder, "GecisProje");

    // Form1'e button + Form2 → senkron ("Yaz")
    g_model.Add("Button", 40, 60);
    forms::NewForm("Form2");
    CHECK(forms::Count() == 2, "Form1 + Form2 (2 form)");
    std::string st, er;
    CHECK(projmgr::SyncActiveProject(&st, &er), "senkron ok (button + Form2 yazıldı)");

    // ------------------------------------------------------------------
    printf("-- A) Global.h: formlar arası geçiş API'si --\n");
    {
        std::string g = Slurp(JoinPathA(pd, "Global.h"));
        CHECK(Contains(g, "const char* Name"), "FormBase::Name alanı var");
        CHECK(Contains(g, "FormBase* Find(const char* name)"), "App::Find(name) var");
        CHECK(Contains(g, "void ShowForm(const char* name)"), "App::ShowForm(name) var");
        CHECK(Contains(g, "void HideForm(const char* name)"), "App::HideForm(name) var");
        CHECK(Contains(g, "void GotoForm(const char* name)"), "App::GotoForm(name) var");
        CHECK(Contains(g, "#include <cstring>"), "strcmp için <cstring> hazır");
    }

    // ------------------------------------------------------------------
    printf("-- B) main.cpp: Name kayıtları + fw=12 + ipucu --\n");
    {
        std::string m = Slurp(JoinPathA(pd, "main.cpp"));
        CHECK(Contains(m, " fw=13"), "MAIN-SIG fw=12 içerir");
        CHECK(Contains(m, "form1.Name = \"Form1\""), "form1.Name atandı");
        CHECK(Contains(m, "form2.Name = \"Form2\""), "form2.Name atandı");
        CHECK(Contains(m, "app.Register(&form1)"), "form1 kayıtlı");
        CHECK(Contains(m, "app.Register(&form2)"), "form2 kayıtlı");
        CHECK(Contains(m, "IMOD::g_app->GotoForm(\"Form2\")"), "main.cpp'de GotoForm ipucu");
        CHECK(Contains(m, "#include \"Form2.h\""), "Form2.h dahil");
    }

    // ------------------------------------------------------------------
    printf("-- C) Click taslağına gerçek adla geçiş ipucu --\n");
    {
        std::string f1 = Slurp(JoinPathA(pd, "Form1.cpp"));
        CHECK(Contains(f1, "void Form1::button1_Click()"), "button1_Click taslağı var");
        CHECK(Contains(f1, "IMOD::g_app->GotoForm(\"Form2\")"),
              "Form1 taslağı Form2'ye geçiş ipucu içerir");
        CHECK(Contains(f1, "// Form geçişi:"), "ipucu açıklama satırı");
        // Form2'de button yok → Form1.cpp ipucu Form2'den Form1'e işaret etmez
        // (Form2.cpp'de Click taslağı yok) — ama Form2'nin dosyası üretilmiş mi
        CHECK(Exists(JoinPathA(pd, "Form2.cpp")), "Form2.cpp üretildi");
    }

    // ------------------------------------------------------------------
    printf("-- D) fw göçü: eski main.cpp (fw'siz) yenilenir --\n");
    {
        std::string mainPath = JoinPathA(pd, "main.cpp");
        std::string cur = Slurp(mainPath);
        // eski dosya üret: fw=13'yi imzadan sil + eski biçim işaret koy
        std::string old = cur;
        size_t sp = old.find(" fw=13");
        CHECK(sp != std::string::npos, "fw=13 imzada bulundu (silmek için)");
        if (sp != std::string::npos) old.erase(sp, 5);
        // eski kayıt biçimi: Name satırları yok — temizle (v7.4 satır biçimi:
        // "    form1.Name = \"Form1\";   // GotoForm/ShowForm ada göre bulur")
        auto EraseLine = [](std::string& s, const std::string& head) {
            size_t n = s.find(head);
            if (n == std::string::npos) return;
            size_t e = s.find('\n', n);
            s.erase(n, (e == std::string::npos ? s.size() : e + 1) - n);
        };
        EraseLine(old, "    form1.Name = \"Form1\";");
        EraseLine(old, "    form2.Name = \"Form2\";");
        old += "// ESKI-ISARET\n";
        CHECK(WriteFileTextA(mainPath, old), "eski biçim main.cpp diske yazıldı");
        CHECK(!Contains(Slurp(mainPath), "fw=13"), "eski dosyada fw=13 yok (doğrulama)");
        // yeniden senkron → imza tutmaz → yenilenir
        std::string st2, er2;
        CHECK(projmgr::SyncActiveProject(&st2, &er2), "senkron #2 ok (göç)");
        std::string m = Slurp(mainPath);
        CHECK(Contains(m, " fw=13"), "göç sonrası fw=13 imza geldi");
        CHECK(Contains(m, "form2.Name = \"Form2\""), "göç sonrası form2.Name geldi");
        CHECK(!Contains(m, "ESKI-ISARET"), "eski dosyanın işareti gitti (tam yenilendi)");
    }

    // ------------------------------------------------------------------
    printf("-- E) fw koruma: eşleşen imza → kullanıcı düzeni DURUR --\n");
    {
        std::string mainPath = JoinPathA(pd, "main.cpp");
        std::string cur = Slurp(mainPath);
        CHECK(Contains(cur, " fw=13"), "dosya fw=13'lik (önceki bölüm)");
        cur += "// KULLANICI-DUZENLEME\n";
        CHECK(WriteFileTextA(mainPath, cur), "kullanıcı düzeni eklendi");
        std::string st3, er3;
        CHECK(projmgr::SyncActiveProject(&st3, &er3), "senkron #3 ok (koruma)");
        std::string m = Slurp(mainPath);
        CHECK(Contains(m, "// KULLANICI-DUZENLEME"), "kullanıcı düzeni KORUNDU (imza eşleşti)");
    }

    // ------------------------------------------------------------------
    printf("-- F) gövde koruma: button1_Click doluysa ipucu sızamaz --\n");
    {
        std::string f1p = JoinPathA(pd, "Form1.cpp");
        std::string cur = Slurp(f1p);
        // kullanıcının gövdesi (rar'dan birebir senaryo):
        //   MessageBoxA(0, "", "", 0);
        size_t h = cur.find("void Form1::button1_Click() {");
        CHECK(h != std::string::npos, "button1_Click bulundu");
        size_t e = cur.find("\n}", h);
        CHECK(e != std::string::npos, "gövde sonu bulundu");
        std::string userBody =
            "void Form1::button1_Click() {\n"
            "    MessageBoxA(0, \"\", \"\", 0);\n"
            "    IGOD::g_app->GotoForm(\"Form2\");   // KULLANICI-KODU";
        cur.replace(h, e - h + 2, userBody);
        CHECK(WriteFileTextA(f1p, cur), "kullanıcı gövdesi yazıldı");
        std::string st4, er4;
        CHECK(projmgr::SyncActiveProject(&st4, &er4), "senkron #4 ok (gövde)");
        std::string f = Slurp(f1p);
        CHECK(Contains(f, "MessageBoxA(0, \"\", \"\", 0);"), "kullanıcının MessageBoxA gövdesi DURUYOR");
        CHECK(Contains(f, "KULLANICI-KODU"), "kullanıcının GotoForm satırı DURUYOR");
        size_t hintCount = 0, pos = 0;
        while ((pos = f.find("// Form geçişi:", pos)) != std::string::npos) { hintCount++; pos += 5; }
        CHECK(hintCount == 0, "taslak ipucu mevcut gövdeye SIÇRAMADI (0 kez)");
    }

    printf("\n=== SONUC: %d PASS / %d FAIL ===\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
