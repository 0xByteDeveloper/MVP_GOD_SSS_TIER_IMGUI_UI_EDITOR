// ============================================================================
//  test_v73_migrate.cpp — kullanıcının GERÇEK projesiyle (ImguimDemo rar'ından)
//  v7.2 → v7.3 göç simülasyonu: LoadDesign → SyncActiveProject ("Yaz")
//  Beklenen: main.cpp fw=3 + Name kayıtlarıyla yenilenir, Global.h yeni API'ye
//  döner, Form1.cpp gövdeleri (MessageBoxA + combo işleyici) HARFI HARİNE korunur.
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

int main() {
    printf("=== v7.3 GÖÇ: kullanıcının ImguimDemo projesi ===\n");
    // 1) rar'dan çıkan projeyi kopyala (orijinaline dokunma)
    system("rm -rf /tmp/mig && mkdir -p /tmp/mig/docs && "
           "cp -r /home/z/my-project/work/ImguiDemo/ImguimDemo /tmp/mig/docs/ImguimDemo");
    std::string pd = "/tmp/mig/docs/ImguimDemo";
    CHECK(Exists(JoinPathA(pd, "Forms.info")), "kullanıcı projesi kopyalandı (Forms.info var)");

    // 2) sahte APPDATA (SDK kurulu değilse kur)
    std::string tmp = "/tmp/mig/roaming";
    MkDirsA(tmp);
    setenv("APPDATA", tmp.c_str(), 1);
    std::string serr;
    if (!sdkint::IsInstalled()) sdkint::InstallFromEditor(&serr);

    // 3) editör akışı: projeyi benimse + tasarımı yükle (Forms.info + FormN.info)
    g_catalog.LoadBuiltin();
    forms::Init();
    std::string sln = JoinPathA(pd, "ImguimDemo.sln");
    projmgr::ProjectEntry* pe = projmgr::AdoptProject(pd, sln, 2019);
    CHECK(pe != nullptr, "AdoptProject ok (geçmişe alındı)");
    std::string note; bool had = false;
    CHECK(projmgr::LoadDesign(*pe, &note, &had), "LoadDesign ok");
    CHECK(had, "tasarım diskten geldi (hadDesign=true)");
    CHECK(forms::Count() == 2, "2 form yüklendi: Form1 + Form2");
    bool hasButton1 = false, hasCombo1 = false;
    for (auto* c : forms::At(0)->model.ctrls) {
        if (c->name == "button1") hasButton1 = true;
        if (c->name == "combo1") hasCombo1 = true;
    }
    CHECK(hasButton1 && hasCombo1, "Form1: button1 + combo1 geri yüklendi");

    // 4) "Yaz" (senkron) → v7.3 göçü
    std::string st, er;
    CHECK(projmgr::SyncActiveProject(&st, &er), ("senkron ok" + (er.empty() ? "" : " err=" + er)).c_str());

    // 5) doğrulamalar
    std::string m = Slurp(JoinPathA(pd, "main.cpp"));
    CHECK(Contains(m, " fw=3"), "main.cpp: fw=3 imzası (eski dosya yenilendi)");
    CHECK(Contains(m, "form1.Name = \"Form1\"") && Contains(m, "form2.Name = \"Form2\""),
          "main.cpp: iki form da Name ile kayıtlı");
    CHECK(!Contains(m, "// ikincil formları açmak için"), "eski ipucu satırı gitti");
    std::string g = Slurp(JoinPathA(pd, "Global.h"));
    CHECK(Contains(g, "void GotoForm(const char* name)"), "Global.h: GotoForm API geldi");
    std::string f1 = Slurp(JoinPathA(pd, "Form1.cpp"));
    CHECK(Contains(f1, "MessageBoxA(0, \"\", \"\", 0);"), "Form1 button1_Click gövdesi KORUNDU (MessageBoxA)");
    CHECK(Contains(f1, "std::to_string(combo1.Selected)"), "Form1 combo1_SelectionChanged gövdesi KORUNDU");
    CHECK(Contains(f1, "void Form1::button1_Click()"), "button1_Click taslak yerinde");
    std::string f2 = Slurp(JoinPathA(pd, "Form2.cpp"));
    CHECK(Contains(f2, "void Form2::button2_Click()"), "Form2 button2_Click duruyor");
    CHECK(Exists(JoinPathA(pd, "ImguimDemo.sln")), ".sln yerinde (klasör içinde)");

    // 6) kullanıcı artık temiz API yazabilir — derleme denemesi main.cpp + gövdelerle
    //    (button1_Click'e GotoForm("Form2") koyup mingw ile derle — bash tarafında)
    printf("\n=== SONUC: %d PASS / %d FAIL ===\n", g_pass, g_fail);
    printf("PROJE: %s\n", pd.c_str());
    return g_fail == 0 ? 0 : 1;
}
