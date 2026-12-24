// ============================================================================
//  test_v86_logic.cpp — v8.6 ÇÖKÜŞ ADLİ BİLİMİ doğrulamaları
//  (kullanıcı: "imgui demo'ya log kodu ekle — neden çöktüğünü injector.exe ile
//   paylaşsın ve .txt ile debug atsın" + "hazır pointer koymuşsun, bulucu ile
//   yapalım") — Wine/Windows GEREKMEZ
//    A) ÇÖKÜŞ ADLİ BİLİMİ: VEH + SUEF + rapor dosyaları + minidump
//    B) injector'a paylaşım: ImguimDemo_status.txt kalp atışı + CRASH satırı
//    C) SEH KORUMASI: ScFrameGuarded + __except + kurtarma (g_scFallReq)
//    D) LOG KİLİDİ: iki thread kilitsiz FILE* YAZAMAZ (çöküş kaynağıydı)
//    E) YIKIM SIRALAMASI: önce pasif + ScWaitBusy, sonra unhook/yıkım
//    F) HAZIR OFSET YOK: exe-desen bulucu (CreateDevice ppDevice arg)
//    G) Rapor içerikleri: suçlu modül çözümü, SON AŞAMA, istisna adları
//    H) DllMain: ScDbgInit İLK İŞ (erken çöküşler bile loglanır)
//    I) io.DeltaTime (NewFrame doğrulaması) + font geri çekilmesi
// ============================================================================
#include "../src/buildint.h"
#include "../src/imgod.h"
#include "../src/codegen.h"
#include "../src/forms.h"
#include "../src/projmgr.h"
#include "../src/sdkint.h"
#include "../src/model.h"
#include "../src/theme.h"
#include <cstdio>
#include <cstdlib>
#include <string>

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
static bool NOHAS(const std::string& f, const std::string& needle) {
    return SLURP(f).find(needle) == std::string::npos;
}

int main() {
    std::string tmp = "/tmp/v86logic";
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
    p.name = "V86Scene";
    p.folder = tmp;
    p.vsYear = 2019;
    p.backend = (int)EditorBackend::DX8;      // kullanıcı senaryosu: dx8 + SCENE
    p.themeId = 0;
    p.openAfter = false;
    std::string err;
    if (!projmgr::CreateProject(p, &err)) { printf("CreateProject: %s\n", err.c_str()); return 1; }
    g_model.formW = 872; g_model.formH = 600;
    if (Ctrl* b = g_model.Add("Button", 40, 40)) b->Set("Text", "Test");
    forms::SetProjectDll(true);
    forms::SetPanelScene(true);               // PANEL: SCENE (çöken senaryo)
    std::string st, er;
    ck("SCENE projesi senkron OK", projmgr::SyncActiveProject(&st, &er));
    std::string pd = JoinPathA(tmp, "V86Scene");
    std::string dm = JoinPathA(pd, "dllmain.cpp");

    printf("== A) ÇÖKÜŞ ADLİ BİLİMİ: yakalayıcılar + rapor dosyaları ==\n");
    ck("VEH kurulur (AddVectoredExceptionHandler)", HAS(dm, "AddVectoredExceptionHandler(1, ScVeh)"));
    ck("SUEF kurulur + önceki zincir KORUNUR (mt2hook v2.3 tekniği)",
       HAS(dm, "SetUnhandledExceptionFilter(ScSuef)") && HAS(dm, "g_prevSuef"));
    ck("VEH asla yutmaz (EXCEPTION_CONTINUE_SEARCH)", HAS(dm, "return EXCEPTION_CONTINUE_SEARCH;          // asla yutmaz"));
    ck("rapor: ImguimDemo_crash.txt yazılır", HAS(dm, "ImguimDemo_crash.txt"));
    ck("rapor: iz dosyası ImguimDemo_debug.txt (scene.log GİTTİ)",
       HAS(dm, "ImguimDemo_debug.txt") && NOHAS(dm, "scene.log"));
    ck("rapor: minidump denemesi (dbghelp)", HAS(dm, "MiniDumpWriteDump"));
    ck("rapor: yeniden giriş kilidi (g_inCrash)", HAS(dm, "InterlockedCompareExchange(&g_inCrash, 1, 0)"));
    ck("rapor: rapor yalnız BİR kez (g_crashDone)", HAS(dm, "g_crashDone"));
    ck("çöküş anında CRT YASAK: CreateFileW/WriteFile kanalı",
       HAS(dm, "ScNsWriteAll") && HAS(dm, "WriteFile"));
    ck("istisna ADLARI Türkçe açıklamalı (ScExcName)", HAS(dm, "ScExcName"));
    ck("erişim türü çözümü (read/write/DEP)",
       HAS(dm, "OKUMA (read)") && HAS(dm, "YAZMA (write)") && HAS(dm, "CALISTIRMA (DEP)"));

    printf("== B) injector.exe ile paylaşım (durum dosyası) ==\n");
    ck("canlı durum: ImguimDemo_status.txt", HAS(dm, "ImguimDemo_status.txt"));
    ck("kalp atışı her saniye (ScStatusHeartbeat)", HAS(dm, "ScStatusHeartbeat"));
    ck("render döngüsünde kalp atışı bağlantısı", HAS(dm, "s_statT = tNow; ScStatusHeartbeat()"));
    ck("CRASH satırı status.txt'ye DÜŞER (injector anında görür)",
       HAS(dm, "s2 = ScAps(s2, e2, \"CRASH \")"));
    ck("ALIVE satırı: mod/kancı/kare/aşama bilgisi",
       HAS(dm, "ALIVE mod=") && HAS(dm, "asama="));

    printf("== C) SEH KORUMASI (çöküşü yakala — oyun YAŞASIN) ==\n");
    ck("ScFrameGuarded var", HAS(dm, "ScFrameGuarded"));
    ck("MSVC için __try/__except gövdesi", HAS(dm, "__except (ScCrashFilter(GetExceptionInformation()))"));
    ck("except filtresi rapor yazar + yakalar (EXECUTE_HANDLER)",
       HAS(dm, "return EXCEPTION_EXECUTE_HANDLER;            // yakala: oyun yaşasın"));
    ck("kurtarma isteği bayrağı (g_scFallReq)", HAS(dm, "g_scFallReq"));
    ck("ScEndScene kancalı çerçeveyi korumalı çağırır", HAS(dm, "int gr = ScFrameGuarded(self)"));
    ck("yakalanınca kanca ANINDA iner (ScUnhookDev(self))",
       HAS(dm, "ScUnhookDev(self);            // vtable'ı HEMEN geri koy"));
    ck("render thread kurtarmayı uygular ([KURTARMA] bloğu)",
       HAS(dm, "[KURTARMA] sahnede cokus YAKALANDI"));
    ck("MinGW x86 için korumasız yedek yol (VEH raporlar)",
       HAS(dm, "x86 MinGW: VEH raporlar"));
    ck("64+ VEH isabetinde kendini kapat (oyunu kurtar)",
       HAS(dm, "h >= 64 && g_sceneMode"));

    printf("== D) LOG KİLİDİ (v8.5'teki çöküş kaynağı) ==\n");
    ck("kritik bölüm: EnterCriticalSection/LeaveCriticalSection",
       HAS(dm, "EnterCriticalSection(&g_dbgCs)") && HAS(dm, "LeaveCriticalSection(&g_dbgCs)"));
    ck("ScLog thread etiketli (tID) + tick", HAS(dm, "[t%lu]") || HAS(dm, "t%lu"));
    ck("çöküş anında TryEnterCriticalSection (kilit ölmüş olabilir)",
       HAS(dm, "TryEnterCriticalSection(&g_dbgCs)"));

    printf("== E) YIKIM SIRALAMASI (v8.5 yarışı) ==\n");
    ck("bekleme yardımcısı ScWaitBusy", HAS(dm, "ScWaitBusy"));
    ck("SceneShutdown: ÖNCE pasif → bekle → unhook",
       HAS(dm, "g_sceneMode = false;                      // v8.6: ÖNCE pasif"));
    ck("F9 SAHNE→DISARIDA: kare yarışı beklenir",
       HAS(dm, "ScWaitBusy(500);                    // v8.6: oyun thread'i kareden çıksın"));
    ck("bekçi düşüşü de bekler (v8.8: 500→2000 ms)",
       HAS(dm, "ScWaitBusy(2000);                   // v8.8: içerideki kare bitsin"));

    printf("== F) HAZIR OFSET YOK — exe-desen bulucu ==\n");
    ck("SC_KNOWN tablosu KALDIRILDI", NOHAS(dm, "SC_KNOWN"));
    ck("sabit ofsetler KALDIRILDI (0x47EB34 / 0x280C8C)",
       NOHAS(dm, "0x47EB34") && NOHAS(dm, "0x280C8C"));
    ck("exe-desen taraması: ScScanCreateDevicePattern", HAS(dm, "ScScanCreateDevicePattern"));
    ck("x86 desen: push imm32 (68) taranır", HAS(dm, "*(uint8_t*)p != 0x68"));
    ck("CreateDevice vtable ofsetleri (0x3C/0x40 d3d8/d3d9)",
       HAS(dm, "0x3C : 0x40"));
    ck("bulunan aday slot-değer doğrulamasından geçer",
       HAS(dm, "ScLooksLikeDevice(dv2)"));
    ck("erken enjekte: boş global bekleme (10 deneme)",
       HAS(dm, "bekleniyor (%d/10)"));
    ck("desen bulunamazsa bellek taraması yedeği DURUR",
       HAS(dm, "bellek taramasina geciliyor"));
    ck("zayıf doğrulama 12 slota çıkarıldı (fabrika sahteciliğine karşı)",
       HAS(dm, "const int idx[12]"));

    printf("== G) rapor içerikleri ==\n");
    ck("SUÇLU BÖLGE çözümü (modül+ofset)", HAS(dm, "SUCLU BOLGE"));
    ck("SON AŞAMA raporda", HAS(dm, "SON ASAMA"));
    ck("yazmaçlar raporda (EIP/RIP)", HAS(dm, "EIP=") && HAS(dm, "RIP="));
    ck("yığın taraması (çağrı zinciri adayları)", HAS(dm, "cagri zinciri"));
    ck("sahne durumu raporda (kancı/kare/font)",
       HAS(dm, "Sahne durumu : mod="));
    ck("modül önbelleği: exe/d3d8/d3d9 kendi dll", HAS(dm, "ScModCacheAdd(\"d3d8.dll\""));

    printf("== H) DllMain: erken kurulum ==\n");
    ck("ScDbgInit DllMain'de İLK İŞ olarak çağrılır", HAS(dm, "ScDbgInit();"));
    ck("detach: ScDbgDetach (SUEF zinciri geri)", HAS(dm, "ScDbgDetach();"));
    ck("cs DllMain'de kurulur (CS her ScLog'tan önce hazır)",
       HAS(dm, "InitializeCriticalSection(&g_dbgCs)"));

    printf("== I) ImGui + font sağlığı ==\n");
    ck("io.DeltaTime atanır (NewFrame doğrulaması)", HAS(dm, "io.DeltaTime = dt"));
    ck("font başarısızsa 90 kare geri çekilme", HAS(dm, "s_nextTry = g_scFrames + 90"));
    ck("aşama işaretleri: g_scStage", HAS(dm, "g_scStage"));
    ck("aşama raporlanır: HB kalp atışında asama=%s", HAS(dm, "asama=%s"));
    ck("render thread sahne modunda uyur (CPU israfı yok)",
       HAS(dm, "else Sleep(4);"));

    printf("== J) window modu REGRESYON (sahne kapalı DLL) ==\n");
    forms::SetPanelScene(false);
    ck("window modu senkron OK", projmgr::SyncActiveProject(&st, &er));
    ck("window modunda sahne/adli-bilim bloğu üretilMEdi (ScEndScene yok)",
       NOHAS(dm, "ScEndScene"));
    ck("window modunda ImGui_ImplWin32 Init DURUYOR",
       HAS(dm, "ImGui_ImplWin32_Init(h->hwnd)"));

    printf("\nSONUÇ: %d PASS / %d FAIL\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
