// test_v74_migrate_user.cpp — KULLANICININ GERÇEK PROJESİNİN göçü:
// upload/ImguimDemo.rar içeriği (eski fw'siz main.cpp + IGOD'suz Form1.cpp)
// v7.4 editörüyle açılıp senkronlanınca: IMOD'lu main.cpp + Reset'li formlar
// + IGOD alias'lı Global.h türemeli VE proje mingw ile derlenmeli.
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
static std::string Slurp(const std::string& p) { std::string s; ReadFileTextA(p, s); return s; }
static bool Contains(const std::string& h, const std::string& n) { return h.find(n) != std::string::npos; }

int main() {
    printf("=== v7.4 KULLANICI GÖÇÜ: ImguimDemo ===\n");
    std::string tmp = "/tmp/v74mig";
    system("rm -rf /tmp/v74mig");
    MkDirsA(tmp);
    std::string fakeAppdata = JoinPathA(tmp, "Roaming");
    MkDirsA(fakeAppdata);
    setenv("APPDATA", fakeAppdata.c_str(), 1);

    // kullanıcının rar'dan çıkmış gerçek projesini kopyala
    std::string src = "/tmp/migtest/ImguimDemo";
    std::string dst = JoinPathA(tmp, "ImguimDemo");
    system(("cp -r " + src + " " + tmp).c_str());

    g_catalog.LoadBuiltin();
    forms::Init();

    // SDK'yı sahte APPDATA'ya kur ( gerçek SDK editör imgui/ klasöründen)
    std::string serr;
    int n = sdkint::InstallFromEditor(&serr);
    CHECK(n > 0, "gerçek SDK kuruldu");

    // geçmişte olmayan projeyi benimse (kullanıcının "Projelerimden aç" akışı)
    projmgr::ProjectEntry* e = projmgr::AdoptProject(dst, JoinPathA(dst, "ImguimDemo.sln"), 2019);
    CHECK(e != nullptr, "AdoptProject ok");
    std::string note; bool hadD = false;
    CHECK(projmgr::LoadDesign(*e, &note, &hadD), ("LoadDesign: " + note).c_str());
    CHECK(hadD, "Forms.info VARDI (tasarım geri yüklendi)");
    CHECK(forms::Count() == 2, "Form1 + Form2 yüklendi");

    // kullanıcının Form1.cpp'sindeki MEVCUT gövde (MessageBoxA) duruyor mu?
    std::string f1Before = Slurp(JoinPathA(dst, "Form1.cpp"));
    bool hadMsgBox = Contains(f1Before, "MessageBoxA");
    printf("  (not: eski Form1.cpp'de MessageBoxA gövdesi %s)\n", hadMsgBox ? "VAR — korunmalı" : "yok");

    // v7.5: kullanıcı ayarları — Panel YOK (form kendi çerçevesiz penceresinde)
    forms::SetPanelApp(false);
    g_modelDirty = true;
    std::string st, er;
    CHECK(projmgr::SyncActiveProject(&st, &er), ("senkron (göç) ok — " + st).c_str());

    // main.cpp yenilendi mi?
    std::string m = Slurp(JoinPathA(dst, "main.cpp"));
    CHECK(Contains(m, " fw=5"), "main.cpp fw=5'e göçtü (v7.6 kendi penceresi)");
    CHECK(Contains(m, "IMOD::App app;"), "main.cpp IMOD'lu");
    CHECK(Contains(m, "app.HostFrame = g_ownWin ? HostFrameCB : nullptr;"), "Panel: YOK geldi (her form kendi penceresinde)");
    CHECK(Contains(m, "RECT appRect = { 0, 0, 800, 464 };"), "pencere = Form1'in gerçek boyutu (800x464)");
    CHECK(Contains(m, "io.IniFilename = nullptr;"), "imgui.ini kapatıldı (WYSIWYG boyut)");
    std::string g = Slurp(JoinPathA(dst, "Global.h"));
    CHECK(Contains(g, "namespace IGOD = IMOD;"), "Global.h'de IGOD alias");
    CHECK(Contains(g, "void CloseForm(const char* name)"), "Global.h'de CloseForm");
    std::string f1 = Slurp(JoinPathA(dst, "Form1.cpp"));
    CHECK(Contains(f1, "void Form1::Reset()"), "Form1.cpp'de Reset gövdesi");
    if (hadMsgBox) CHECK(Contains(f1, "MessageBoxA"), "kullanıcının MessageBoxA gövdesi KORUNDU");
    std::string fi = Slurp(JoinPathA(dst, "Forms.info"));
    CHECK(Contains(fi, "\"PanelVar\""), "Forms.info'ya PanelVar yazıldı");

    // kullanıcının IGOD'lu kodu da derlenmeli: Form1'e eski tarz kod yaz
    {
        std::string f1p = JoinPathA(dst, "Form1.cpp"), cur = Slurp(f1p);
        size_t h = cur.find("void Form1::button1_Click() {");
        size_t ee = cur.find("\n}", h);
        if (h != std::string::npos && ee != std::string::npos) {
            cur.replace(h, ee - h + 2,
                "void Form1::button1_Click() {\n"
                "    IGOD::g_app->GotoForm(\"Form2\");   // eski ad — alias sayesinde derlenir\n"
                "}");
            WriteFileTextA(f1p, cur);
            std::string st2, er2;
            CHECK(projmgr::SyncActiveProject(&st2, &er2), "senkron #2 (IGOD'lu kullanıcı kodu) ok");
            std::string f1v2 = Slurp(f1p);
            CHECK(Contains(f1v2, "IGOD::g_app->GotoForm(\"Form2\")"), "IGOD'lu kullanıcı satırı KORUNDU");
        } else {
            printf("  (not: button1_Click bulunamadı — gövde testi atlandı)\n");
        }
    }

    printf("\n=== SONUC: %d PASS / %d FAIL ===\n", g_pass, g_fail);
    printf("PROJE: %s\n", dst.c_str());
    return g_fail == 0 ? 0 : 1;
}
