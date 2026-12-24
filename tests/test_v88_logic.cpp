// ============================================================================
//  test_v88_logic.cpp — v8.8 doğrulamaları
//   A) ALT-TAB KORUMASI: oyun arka plandayken SAHNE bekçisi artık formları
//      PENCERE moduna düşürmez (v8.7'deki "alt-tab = sanki F9'a basmışım"
//      hatası). Sessizlik, ön plan/önem kontrolünden geçmeden düşüş sayılmaz.
//   B) YARIM-KARE KALKANI: kare ortasında çöküş yakalanırsa ImGui bağlamı
//      yıkılır (ScCtxNuke) + girşte kapanmamış kare EndFrame ile kapatılır →
//      "Forgot to call Render()/EndFrame()" doğrulaması (imgui.cpp:10169 —
//      kullanıcının Abort/Retry/Ignore kutusu) imkânsızlaşır.
//   C) SceneShutdown kullanım-sonrası korkusu: oyun thread'i karede takılırsa
//      bağlam YIKILMAZ (bilinçli bırakılır).
//   D) VS TARZI HİZALAMA KILAVUZLARI (snap.h saf mantık): sürüklenen nesne
//      yakındaki nesnenin sol/sağ/merkez X, üst/alt/merkez Y çizgisine yapışır;
//      eşik dışında yapışmaz; en yakın aday kazanır; form kenarı da hedeftir.
//   E) v8.8 imzaları (başlık, fw=15, README notu, editör kaynağı işaretleri)
// ============================================================================
#include "../src/buildint.h"
#include "../src/imgod.h"
#include "../src/codegen.h"
#include "../src/forms.h"
#include "../src/projmgr.h"
#include "../src/sdkint.h"
#include "../src/model.h"
#include "../src/theme.h"
#include "../src/snap.h"      // v8.8: saf hizalama mantığı
#include <cstdio>
#include <cstdlib>
#include <string>
#include <cmath>

static int g_pass = 0, g_fail = 0;
static void ck(const char* msg, bool ok) {
    if (ok) { printf("  [PASS] %s\n", msg); g_pass++; }
    else    { printf("  [FAIL] %s\n", msg); g_fail++; }
}
static std::string SLURP(const std::string& f) {
    std::string t;
    FILE* fp = fopen(f.c_str(), "rb");
    if (!fp) return "";
    char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, fp)) > 0) t.append(buf, n);
    fclose(fp);
    return t;
}
static bool HAS(const std::string& f, const std::string& needle) {
    return SLURP(f).find(needle) != std::string::npos;
}
static bool POS_BEFORE(const std::string& f, const std::string& a, const std::string& b) {
    std::string t = SLURP(f);
    size_t pa = t.find(a), pb = t.find(b);
    return pa != std::string::npos && pb != std::string::npos && pa < pb;
}
static bool FEQ(float a, float b) { return std::fabs(a - b) < 0.01f; }

int main() {
    // =========================================================================
    printf("== A+B+C) DLL şablonu — SAHNE bloğu v8.8 düzeltmeleri ==\n");
    std::string tmp = "/tmp/v88logic";
    system(("rm -rf " + tmp).c_str());
    MkDirsA(tmp);
    std::string fakeAppdata = JoinPathA(tmp, "Roaming");
    MkDirsA(fakeAppdata);
    setenv("APPDATA", fakeAppdata.c_str(), 1);
    std::string serr;
    if (sdkint::InstallFromEditor(&serr) <= 0) { printf("  [FAIL] SDK: %s\n", serr.c_str()); g_fail++; }
    g_catalog.LoadBuiltin();
    forms::Init();
    projmgr::CreateParams p;
    p.name = "V88Snap";
    p.folder = tmp;
    p.vsYear = 2019;
    p.backend = (int)EditorBackend::DX8;      // kullanıcı senaryosu: dx8 + SCENE + DLL
    p.themeId = 0;
    p.openAfter = false;
    std::string err;
    if (!projmgr::CreateProject(p, &err)) { printf("CreateProject: %s\n", err.c_str()); return 1; }
    g_model.formW = 430; g_model.formH = 460;
    if (Ctrl* b = g_model.Add("Button", 40, 40)) b->Set("Text", "Test");
    forms::SetProjectDll(true);
    forms::SetPanelScene(true);
    std::string st, er;
    ck("SCENE projesi senkron OK", projmgr::SyncActiveProject(&st, &er));
    std::string pd = JoinPathA(tmp, "V88Snap");
    std::string dm = JoinPathA(pd, "dllmain.cpp");

    printf("== A) alt-tab koruması (bekçi ön plan duyarlı) ==\n");
    ck("ön plan/ölçek kontrolü: IsIconic(g_scWnd) + GetForegroundWindow",
       HAS(dm, "IsIconic(g_scWnd)") && HAS(dm, "GetForegroundWindow()"));
    ck("arka plan kararı: arka = IsIconic || !fg || fg != g_scWnd",
       HAS(dm, "arka = IsIconic(g_scWnd) || !fg || fg != g_scWnd;"));
    ck("arka planda sayaç tazelenir (düşüş YOK): g_scWatchT = now",
       HAS(dm, "sessizlik beklendik — sayacı tazele"));
    ck("pencere yeniden doğarsa yeniden aranır: g_scWnd = FindHostWnd()",
       HAS(dm, "g_scWnd = FindHostWnd();"));
    ck("v8.7 hatasının izahı yorumda (alt-tab)",
       HAS(dm, "alt-tab"));

    printf("== B) yarım-kare kalkanı (ImGui doğrulama kutusu önlendi) ==\n");
    ck("ScCtxNuke tanımı var", HAS(dm, "static void ScCtxNuke()"));
    ck("çöküşte bağlam yıkılır: ScCtxNuke() çağrısı",
       HAS(dm, "                    ScCtxNuke();"));
    ck("SIRA: ScCtxNuke, kanca indirme/panel düşüşünden ÖNCE (kilit bizdeyken)",
       POS_BEFORE(dm, "ScCtxNuke();", "ScUnhookDev(self);") &&
       POS_BEFORE(dm, "ScCtxNuke();", "InterlockedExchange(&g_scFallReq, 1);   // render thread"));
    ck("busy kilidi çöküş işlendikten SONRA bırakılır",
       POS_BEFORE(dm, "InterlockedExchange(&g_scFallReq, 1);   // render thread",
                  "InterlockedExchange(&g_scBusy, 0);"));
    ck("yarım kare girşte kapatılır: if (g_scFrameOpen) { ... ImGui::EndFrame()",
       HAS(dm, "if (g_scFrameOpen) {") && HAS(dm, "        ImGui::EndFrame();"));
    ck("NewFrame sonrası açık işareti: g_scFrameOpen = 1",
       HAS(dm, "    g_scFrameOpen = 1;"));
    ck("Render sonrası kapalı işareti: g_scFrameOpen = 0",
       HAS(dm, "    g_scFrameOpen = 0;"));
    ck("kalkan açıklaması imgui.cpp:10169 referansı",
       HAS(dm, "imgui.cpp:10169"));

    printf("== C) SceneShutdown takılma güvenliği + bekçi süreleri ==\n");
    ck("takılan thread'de bağlam BILINÇLI birakilir",
       HAS(dm, "baglam bilincli birakildi"));
    ck("takılma durumu saptanır: bool takildi = (g_scBusy != 0)",
       HAS(dm, "bool takildi = (g_scBusy != 0);"));
    ck("pencere modu düşüş bekleme süreleri 500→2000 (en az 2 yer)",
       SLURP(dm).find("ScWaitBusy(2000)") != std::string::npos &&
       SLURP(dm).find("ScWaitBusy(2000)", SLURP(dm).find("ScWaitBusy(2000)") + 1) != std::string::npos);

    printf("== D) snap.h — VS tarzı hizalama kılavuzları (saf mantık) ==\n");
    {
        using namespace snap;
        // hedef: x=100..200, y=50..80 (merkez x=150, y=65)
        Rect tg1{ 100, 50, 200, 80 };
        // 1) sol kenar yakını (grup l=104 → 4px) → YAPIŞIR (dx=-4'le 100'e)
        {
            Rect g{ 104, 200, 164, 224 };
            Result r = Calc(g, &tg1, 1, 430, 460, 6.0f);
            ck("sol kenar yapismasi: dx = -4 (104 → 100)", FEQ(r.dx, -4.0f));
            ck("kılavuz çizgisi aktif ve doğru çizgide (x=100)",
               r.gx.active && FEQ(r.gx.pos, 100.0f));
            ck("kılavuz uzanımı grup∪hedef (200..224 ∪ 50..80 → 50..224)",
               FEQ(r.gx.from, 50.0f) && FEQ(r.gx.to, 224.0f));
        }
        // 2) eşik dışı (7px) → yapışmaz
        {
            Rect g{ 107, 200, 167, 224 };
            Result r = Calc(g, &tg1, 1, 430, 460, 6.0f);
            ck("esik disi (7px > 6px): yapisma YOK", !r.gx.active && FEQ(r.dx, 0.0f));
        }
        // 3) üst kenar Y yapışması
        {
            Rect g{ 300, 55, 360, 95 };
            Result r = Calc(g, &tg1, 1, 430, 460, 6.0f);
            ck("ust kenar yapismasi: dy = -5 (55 → 50)", FEQ(r.dy, -5.0f));
            ck("yatay kılavuz y=50'de", r.gy.active && FEQ(r.gy.pos, 50.0f));
        }
        // 4) merkez hizası
        {
            Rect g{ 300, 200, 360, 240 };           // merkez y=220; hedef merkez y=65 → uzak
            Rect tg2{ 300, 212, 400, 228 };         // merkez y=220 → grup merkezine 0px
            Rect tv[2] = { tg1, tg2 };
            Result r = Calc(g, tv, 2, 430, 460, 6.0f);
            ck("merkez-merkez hizası: dy=0 ama kılavuz GÖRÜNÜR",
               r.gy.active && FEQ(r.dy, 0.0f) && FEQ(r.gy.pos, 220.0f));
        }
        // 5) en yakın aday kazanır (5px vs 2px)
        {
            Rect tgA{ 95, 300, 195, 320 };          // l=95 → 5px
            Rect tgB{ 102, 400, 202, 420 };         // l=102 → 2px
            Rect tv[2] = { tgA, tgB };
            Rect g{ 100, 500, 160, 520 };
            Result r = Calc(g, tv, 2, 430, 460, 6.0f);
            ck("en yakin aday kazanir: dx = +2 (100 → 102)", FEQ(r.dx, 2.0f));
        }
        // 6) form kenarı hedefi: sağ kenar form genişliğine yapışır
        {
            Rect g{ 360, 300, 427, 340 };           // r=427, formW=430 → 3px
            Result r = Calc(g, nullptr, 0, 430, 460, 6.0f);
            ck("form sag kenari yapismasi: dx=+3 (427 → 430)", FEQ(r.dx, 3.0f));
            ck("form kenari kilavuzu form boyunca uzanir (y 0..460)",
               r.gx.active && FEQ(r.gx.from, 0.0f) && FEQ(r.gx.to, 460.0f));
        }
        // 7) hedef yok + form yok → hiçbir şey olmaz
        {
            Rect g{ 10, 10, 70, 50 };
            Result r = Calc(g, nullptr, 0, 0, 0, 6.0f);
            ck("hedef yok: kılavuz yok", !r.gx.active && !r.gy.active);
        }
        // 8) aynı hizada birden çok hedef → tek çizgi hepsini kapsar
        {
            Rect tgA{ 100, 300, 200, 320 };
            Rect tgB{ 100, 400, 180, 440 };
            Rect tv[2] = { tgA, tgB };
            Rect g{ 104, 200, 164, 240 };
            Result r = Calc(g, tv, 2, 0, 0, 6.0f);
            ck("ayni x'te iki hedef: uzanim 200..440 (ikisini de kapsar)",
               r.gx.active && FEQ(r.gx.from, 200.0f) && FEQ(r.gx.to, 440.0f));
        }
    }

    printf("== E) editör kaynağı — snapline entegrasyonu + v8.8 imzaları ==\n");
    ck("canvas.cpp: snap::Calc entegrasyonu",      HAS("src/canvas.cpp", "snap::Calc("));
    ck("canvas.cpp: kılavuz çizgisi çizimi (v8.10 çoklu)", HAS("src/canvas.cpp", "s_snapGXs.e[k].active"));
    ck("canvas.cpp: ALT ile geçici kapatma (VS)",  HAS("src/canvas.cpp", "!io.KeyAlt"));
    ck("canvas.cpp: ızgara SONRASI hizalama kazanır", HAS("src/canvas.cpp", "hizalama kazan"));
    ck("src/snap.h mevcut (saf mantık)",           HAS("src/snap.h", "namespace snap"));
    ck("dllmain: SAHNE-DLL v8.8 başlığı",          HAS(dm, "SAHNE-DLL v8.8"));
    ck("dllmain: [SAHNE v8.8] yükleyici satırı",   HAS(dm, "[SAHNE v8.8]"));
    ck("dllmain: COKUS RAPORU (v8.8)",             HAS(dm, "COKUS RAPORU (v8.8)"));
    ck("fw=15 imzası",                             HAS(dm, "fw=15"));
    ck("README: v8.8 ALT-TAB KORUMASI notu",       HAS(JoinPathA(pd, "README.md"), "v8.8 ALT-TAB KORUMASI"));
    ck("README: v8.8 YARIM-KARE KALKANI notu",     HAS(JoinPathA(pd, "README.md"), "v8.8 YARIM-KARE KALKANI"));

    printf("== F) v8.8 AUDIT: kancasız (Panel: VAR/YOK) DLL derlenebilirliği ==\n");
    {   // v8.6/v8.7'de SEH kurtarma bloğu + kalp atışı SAHNE sembollerini koşulsuz
        // kullanıyordu → Panel: VAR/YOK DLL üretimi DERLENEMİYORDU (audit bulgusu).
        // v8.8: bu bloklar __SCENESTAT__/__SCENERESCUE__ placeholder'ına alındı.
        forms::SetPanelScene(false);
        std::string st2, er2;
        ck("kancasız proje senkron OK", projmgr::SyncActiveProject(&st2, &er2));
        std::string dm2 = JoinPathA(pd, "dllmain.cpp");
        ck("kancasız dllmain'de sahne sembolü YOK (g_scFallReq)",   !HAS(dm2, "g_scFallReq"));
        ck("kancasız dllmain'de ScStatusHeartbeat YOK",             !HAS(dm2, "ScStatusHeartbeat"));
        ck("kancasız dllmain'de SEH kurtarma bloğu YOK (ScUnhook)", !HAS(dm2, "ScUnhook"));
        ck("kancasız dllmain: F9 = Panel VAR/YOK gövdesi (g_ownWin)", HAS(dm2, "g_ownWin = !g_ownWin;"));
        ck("kancasız dllmain: pencere modu çizimi sürüyor (app.Frame)", HAS(dm2, "if (!g_sceneMode) app.Frame(dt);"));
        ck("kancasız dllmain: fw=15 imzası",                        HAS(dm2, "fw=15"));
        forms::SetPanelScene(true);          // geri sar — teslim edilen senaryo SCENE
        projmgr::SyncActiveProject(&st2, &er2);
    }

    printf("\nSONUC: %d PASS, %d FAIL\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
