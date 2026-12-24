// ============================================================================
//  test_v85_logic.cpp — v8.5 SAHNE ÇÖKÜŞ DÜZELTMESİ doğrulamaları
//  (kullanıcı: "panel=scene iken hep crash yedik" — mt2hook v2.4 kanıtlanmış
//   sistemine hizalama; Wine/Windows GEREKMEZ)
//    A) SCENE dllmain: OYUN PENCERESİ ALT SINIFI YOK (çapraz-thread çöküşü)
//       — girdi mt2hook tarzı: GetAsyncKeyState + raw-input tekerlek
//    B) probe default KAPALI (IMOD_SCENE_PROBE kapısı) — salt-oku doğrulama
//    C) Get* hr-kontrollü geri koyma + SetTexture yalnız başarıda (PURE cihaz)
//    D) DrawUP parçalı (D3D8 üçgen sınırı çöküşü)
//    E) doku referans sızıntısı düzeltildi (GetTexture AddRef → Release)
//    F) window modu REGRESYON: DLL'in KENDİ pencereleri ImGui_ImplWin32 ile
//       kalmaya DEVAM EDER (aynı thread — güvenli)
//    G) fw=15 (eski projeler otomatik yeni şablonu alır)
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
    std::string tmp = "/tmp/v85logic";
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
    p.name = "V85Scene";
    p.folder = tmp;
    p.vsYear = 2019;
    p.backend = (int)EditorBackend::DX8;      // kullanıcı senaryosu: dx8 + SCENE
    p.themeId = 0;
    p.openAfter = false;
    std::string err;
    if (!projmgr::CreateProject(p, &err)) { printf("CreateProject: %s\n", err.c_str()); return 1; }
    g_model.formW = 430; g_model.formH = 460;
    if (Ctrl* b = g_model.Add("Button", 40, 40)) b->Set("Text", "Test");
    forms::SetProjectDll(true);
    forms::SetPanelScene(true);               // PANEL: SCENE (çöken senaryo)
    std::string st, er;
    ck("SCENE projesi senkron OK", projmgr::SyncActiveProject(&st, &er));
    std::string pd = JoinPathA(tmp, "V85Scene");
    std::string dm = JoinPathA(pd, "dllmain.cpp");

    printf("== A) oyun penceresi ALT SINIFI YOK (çöküş kaynağı #1) ==\n");
    ck("alt sınıf YOK: SetWindowLongPtrW(g_scWnd...) üretilMEdi",
       NOHAS(dm, "SetWindowLongPtrW(g_scWnd"));
    ck("alt sınıf YOK: ScWndProc / g_scOldProc kalmadı",
       NOHAS(dm, "ScWndProc") && NOHAS(dm, "g_scOldProc"));
    ck("sahne girdisi: ScInputPoll gömülü", HAS(dm, "ScInputPoll"));
    ck("sahne girdisi: GetAsyncKeyState yoklaması", HAS(dm, "GetAsyncKeyState(vk) & 0x8000") ||
       HAS(dm, "GetAsyncKeyState(VK_LBUTTON) & 0x8000"));
    ck("sahne girdisi: Vk→ImGuiKey tablosu", HAS(dm, "ScVkToKey") && HAS(dm, "ImGuiKey_Tab"));
    ck("sahne girdisi: karakter üretimi ToUnicode", HAS(dm, "ToUnicode(vk"));
    ck("tekerlek: RAW INPUT alıcısı (RIDEV_INPUTSINK — izlemeci)",
       HAS(dm, "RegisterRawInputDevices") && HAS(dm, "RIDEV_INPUTSINK"));
    ck("tekerlek: delta birikimi ATOMİK (InterlockedExchangeAdd)",
       HAS(dm, "InterlockedExchangeAdd(&g_inWheel"));
    ck("girdi penceresi BİZİM (oyununkine dokunmaz): ScInWndProc", HAS(dm, "ScInWndProc"));

    printf("== B) probe default KAPALI (çöküş kaynağı #2) ==\n");
    ck("IMOD_SCENE_PROBE kapısı var", HAS(dm, "IMOD_SCENE_PROBE"));
    ck("probe-siz doğrulama logu (zayıf aralık yolu bildirir)",
       HAS(dm, "zayif dogrulama (slot araligi) kullanilacak"));
    // v8.6: hazır ofset tablosu KALDIRILDI — exe-desen bulucu geldi
    ck("HAZIR OFSET TABLOSU YOK (v8.6: SC_KNOWN/0x47EB34 kalktı)",
       NOHAS(dm, "SC_KNOWN") && NOHAS(dm, "0x47EB34") && NOHAS(dm, "0x280C8C"));
    ck("exe-desen bulucu gömülü (CreateDevice ppDevice arg)",
       HAS(dm, "ScScanCreateDevicePattern"));
    ck("zaten kancalı cihaz geçerli (kendini onarma yolu)",
       HAS(dm, "zaten kancaladigimiz cihaz") || HAS(dm, "&ScEndScene)\n        return true"));

    printf("== C) Get* hr-kontrollü geri koyma (PURE cihaz — #3) ==\n");
    ck("ScGetTexHR (hr döndürür, AddRef bilinçli)", HAS(dm, "ScGetTexHR"));
    ck("başarı bayrakları (hZE/hTex0/...)", HAS(dm, "hTex0 = ScGetTexHR") && HAS(dm, "hZE = ScGetRS"));
    ck("geri koyma yalnız başarıda: 'if (hTex0 && oTex0)'",
       HAS(dm, "if (hTex0 && oTex0)"));
    ck("doku referansı bırakılır (sızıntı düzeltmesi)",
       HAS(dm, "bizimkini birak") || HAS(dm, "AddRef'i birak") || HAS(dm, "(*(void***)oTex0)[2])(oTex0)"));

    printf("== D) DrawUP parçalı (D3D8 sınırı — #4) ==\n");
    ck("parçalı çizim: t0 += 8192 dilimleri", HAS(dm, "t0 += 8192"));
    ck("dx8 pencere çizere de parçalı (D8 bloğu)", HAS(dm, "D8DrawUP(dev, D8PT_TRI, nn"));

    printf("== E) imza + sahne altyapısı kalıcılığı (scene dllmain'i) ==\n");
    ck("fw=15 imzası (şablon yenileme)", HAS(dm, "fw=15"));
    ck("sahne bloğu hâlâ gömülü (SceneEnter/ScEndScene)", HAS(dm, "SceneEnter") && HAS(dm, "ScEndScene"));
    ck("sahne bekçisi durur (15 sn sessizlik → pencere modu)",
       HAS(dm, "ScWatchRecheck"));
    ck("düşüşte cihazı render thread kurar (oyun thread'ine cihaz YASAK)",
       HAS(dm, "!g_sceneMode && !BkGlobalReady()) CreateDevice()"));

    printf("== F) window modu REGRESYON (DLL'in kendi pencereleri) ==\n");
    forms::SetPanelScene(false);              // Panel: YOK — kendi pencere akışı
    ck("window modu senkron OK", projmgr::SyncActiveProject(&st, &er));
    ck("KENDİ pencereleri için ImGui_ImplWin32_Init DURUYOR (aynı thread — güvenli)",
       HAS(dm, "ImGui_ImplWin32_Init(h->hwnd)"));
    ck("window modunda kendi WndProc'u var (dokunulmadı)",
       HAS(dm, "ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam)"));
    ck("window modunda sahne bloğu üretilMEdi (ScEndScene yok)",
       NOHAS(dm, "ScEndScene"));

    printf("\nSONUÇ: %d PASS / %d FAIL\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
