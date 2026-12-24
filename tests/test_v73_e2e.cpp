// ============================================================================
//  test_v73_e2e.cpp — v7.3 UÇTAN UCA: gerçek SDK kur + proje üret + GotoForm
//  kodunu button1_Click'e yaz + MinGW ile DERLE (Wine gerektirmez; mingw şart)
//  Kullanıcı senaryosu: "button1'e ne yazayım?" → IGOD::g_app->GotoForm("Form2")
//  Çalıştır: bash tests/run_v73_e2e.sh
// ============================================================================
#include "../src/imgod.h"
#include "../src/sdkint.h"
#include "../src/projmgr.h"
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

int main(int argc, char** argv) {
    printf("=== v7.3 UÇTAN UCA (gerçek SDK + üretim + derleme hazırlığı) ===\n");
    std::string tmp = "/tmp/v73e2e";
    system(("rm -rf " + tmp).c_str());
    MkDirsA(tmp);
    std::string fakeAppdata = JoinPathA(tmp, "Roaming");
    MkDirsA(fakeAppdata);
    setenv("APPDATA", fakeAppdata.c_str(), 1);

    // 1) GERÇEK SDK kur (editör yanındaki imgui/ → %APPDATA%\imgui_sdk)
    std::string serr;
    int n = sdkint::InstallFromEditor(&serr);
    CHECK(n > 0, ("gerçek SDK kuruldu (" + std::to_string(n) + " dosya)" + (serr.empty() ? "" : " err=" + serr)).c_str());
    CHECK(Exists(JoinPathA(fakeAppdata, "imgui_sdk/src/imgui.cpp")), "SDK/src/imgui.cpp var");
    CHECK(Exists(JoinPathA(fakeAppdata, "imgui_sdk/include/imgui.h")), "SDK/include/imgui.h var");

    // 2) proje üret: Form1 (button + combo) + Form2 (button)
    g_catalog.LoadBuiltin();
    forms::Init();
    projmgr::CreateParams p;
    p.name = "ImguimE2E";
    p.folder = tmp;
    p.vsYear = 2019;
    p.backend = 0;
    p.themeId = 0;
    p.openAfter = false;
    std::string err;
    CHECK(projmgr::CreateProject(p, &err), ("CreateProject ok" + (err.empty() ? "" : " err=" + err)).c_str());

    g_model.Add("Button", 104, 160);
    forms::NewForm("Form2");
    forms::SwitchTo(1);
    g_model.Add("Button", 108, 200);
    forms::SwitchTo(0);
    std::string st, er;
    CHECK(projmgr::SyncActiveProject(&st, &er), "senkron ok (Form1: button+combo, Form2: button)");

    std::string pd = JoinPathA(tmp, "ImguimE2E");

    // 3) kullanıcının SORUSU: button1'e geçiş kodu — tam gövde yaz
    std::string f1p = JoinPathA(pd, "Form1.cpp");
    std::string cur = Slurp(f1p);
    CHECK(Contains(cur, "// Form geçişi: IMOD::g_app->GotoForm(\"Form2\")"),
          "Form1 button1_Click taslağında Form2 ipucu var (üretimden)");
    size_t h = cur.find("void Form1::button1_Click() {");
    size_t e = cur.find("\n}", h);
    CHECK(h != std::string::npos && e != std::string::npos, "button1_Click gövdesi bulundu");
    std::string userBody =
        "void Form1::button1_Click() {\n"
        "    // Form1 → Form2 geçişi (kullanıcının yazdığı kod):\n"
        "    IGOD::g_app->GotoForm(\"Form2\");\n"
        "    // alternatifler:\n"
        "    // IGOD::g_app->ShowForm(\"Form2\");   // Form1 açık kalsın istersen\n"
        "    // IGOD::g_app->HideForm(\"Form1\");   // yalnız Form1'i kapat\n"
        "}";
    cur.replace(h, e - h + 2, userBody);
    CHECK(WriteFileTextA(f1p, cur), "kullanıcı gövdesi yazıldı");

    // Form2'deki button da geri geçiş yapsın (Form2 → Form1)
    std::string f2p = JoinPathA(pd, "Form2.cpp");
    std::string cur2 = Slurp(f2p);
    CHECK(Contains(cur2, "// Form geçişi: IMOD::g_app->GotoForm(\"Form1\")"),
          "Form2 button taslağında Form1 ipucu var (geri dönüş)");
    size_t h2 = cur2.find("void Form2::button2_Click() {");
    size_t e2 = cur2.find("\n}", h2);
    CHECK(h2 != std::string::npos && e2 != std::string::npos, "Form2 button2_Click bulundu");
    std::string userBody2 =
        "void Form2::button2_Click() {\n"
        "    IGOD::g_app->GotoForm(\"Form1\");   // geri dön\n"
        "}";
    cur2.replace(h2, e2 - h2 + 2, userBody2);
    CHECK(WriteFileTextA(f2p, cur2), "Form2 kullanıcı gövdesi yazıldı");

    // 4) main.cpp kontrol: iki form da Name'li
    std::string m = Slurp(JoinPathA(pd, "main.cpp"));
    CHECK(Contains(m, "form1.Name = \"Form1\"") && Contains(m, "form2.Name = \"Form2\""),
          "main.cpp: her iki form da Name ile kayıtlı");

    printf("\n=== SONUC: %d PASS / %d FAIL ===\n", g_pass, g_fail);
    printf("PROJE: %s\n", pd.c_str());
    return g_fail == 0 ? 0 : 1;
}
