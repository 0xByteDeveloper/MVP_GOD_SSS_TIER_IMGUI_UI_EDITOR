// test_v78_logic.cpp — v7.8 mantık testleri: DLL + Panel: VAR → formlar KONAĞIN
// (oyun) penceresinin İÇİNDE hapsolur (64bit_game.exe sınırının DIŞINA ÇIKAMAZ;
// EK panel penceresi YOKTUR). Panel: YOK → v7.7 davranışı (bağımsız pencere).
//  1) DLL + Panel:VAR: dllmain.cpp içinde konak bulma + 3 kelepçe mesajı +
//     owned pencere + takip; README metni; imza panel=1 kind=dll fw=12
//  2) DLL + Panel:YOK: g_ownWin=true; dosya YENİLENİR (panel anahtarı imzada)
//  3) EXE + Panel:VAR regresyonu: main.cpp konak pencere yolu değişmedi
//  4) v7.7 kapanış sırası (çöküş düzeltmesi) DLL şablonunda KORUNDU
#include "../src/imgod.h"
#include "../src/sdkint.h"
#include "../src/projmgr.h"
#include "../src/codegen.h"
#include "../src/forms.h"
#include "../src/model.h"
#include "../src/catalog.h"
#include "../src/vsint.h"
#include <cstdio>
#include <cstdlib>

static int g_pass = 0, g_fail = 0;
static void ck(const char* name, bool ok) {
    printf("  [%s] %s\n", ok ? "PASS" : "FAIL", name);
    if (ok) g_pass++; else g_fail++;
}
static bool Has(const std::string& f, const char* needle) {
    std::string t;
    if (!ReadFileTextA(f, t)) return false;
    return t.find(needle) != std::string::npos;
}
static bool Sync() {
    std::string st, er;
    if (!projmgr::SyncActiveProject(&st, &er)) { printf("sync err=%s\n", er.c_str()); return false; }
    return true;
}

static void SetupProject(const std::string& tmp, const char* name, bool panelYok) {
    std::string fakeAppdata = JoinPathA(tmp, "Roaming");
    setenv("APPDATA", fakeAppdata.c_str(), 1);
    g_catalog.LoadBuiltin();
    forms::Init();
    projmgr::CreateParams p;
    p.name = name;
    p.folder = tmp;
    p.vsYear = 2019;
    p.backend = 0;      // DX11
    p.themeId = 0;
    p.openAfter = false;
    std::string err;
    if (!projmgr::CreateProject(p, &err)) { printf("CreateProject err=%s\n", err.c_str()); exit(1); }
    g_model.formW = 480; g_model.formH = 420;
    g_model.formProps["ClientSize"] = "480, 420";
    if (Ctrl* b1 = g_model.Add("Button", 60, 60)) { b1->Set("Text", "Form2 A\303\247"); b1->w = 200; b1->h = 44; }
    forms::NewForm("Form2");
    forms::SwitchTo(1);
    g_model.formW = 360; g_model.formH = 300;
    if (Ctrl* tb2 = g_model.Add("TextBox", 60, 60)) { tb2->w = 240; tb2->h = 30; }
    forms::SwitchTo(0);
    forms::SetPanelApp(panelYok ? false : true);   // panelYok → Panel: YOK
    forms::SetProjectDll(true);                    // v7.8: DLL + panel ARTIK ANLAMLI
}

int main() {
    std::string tmp = "/tmp/v78logic";
    system(("rm -rf " + tmp).c_str());
    MkDirsA(tmp);
    std::string fakeAppdata = JoinPathA(tmp, "Roaming");
    MkDirsA(fakeAppdata);
    setenv("APPDATA", fakeAppdata.c_str(), 1);
    std::string serr;
    if (sdkint::InstallFromEditor(&serr) <= 0) { printf("SDK kurulum hatasi: %s\n", serr.c_str()); return 1; }

    printf("== 1) DLL + Panel: VAR — formlar KONAĞIN (oyun) penceresi içinde ==\n");
    SetupProject(tmp, "DllPanelVar", false);
    if (!Sync()) return 1;
    std::string pd = JoinPathA(tmp, "DllPanelVar");
    std::string dm = JoinPathA(pd, "dllmain.cpp");
    ck("dllmain.cpp üretildi", FileExistsA(dm));
    ck("Panel:VAR → g_ownWin = false (konak içi kip)", Has(dm, "static bool g_ownWin = false;"));
    ck("konak (oyun) penceresi ARAMA (EnumWindows)", Has(dm, "static HWND FindHostWnd()"));
    ck("konak istemci dikdörtgeni (sınır)", Has(dm, "static bool HostBoundsScreen(RECT* out)"));
    ck("kelepçe koşulu (sahiplenilmiş pencere)", Has(dm, "static bool FormClamped(HWND h)"));
    ck("WM_MOVING kelepçesi (sürüklerken kenarda durur)", Has(dm, "case WM_MOVING:"));
    ck("WM_SIZING kelepçesi", Has(dm, "case WM_SIZING:"));
    ck("WM_WINDOWPOSCHANGING kelepçesi (programatik taşıma)", Has(dm, "case WM_WINDOWPOSCHANGING:"));
    ck("form penceresi KONAĞA SAHİP (owned) yapılır", Has(dm, "SetWindowLongPtrW(hh->hwnd, GWLP_HWNDPARENT, (LONG_PTR)g_hostWnd);"));
    ck("owned yaratım: konaklı pencere görev çubuğuna DÜŞMEZ", Has(dm, "inHost ? 0 : WS_EX_APPWINDOW"));
    ck("panel kipinde konak istemcisine ORTALANIR", Has(dm, "ilk: konak içinde ortala"));
    ck("konak taşınınca formlar BİRLİKTE hareket eder", Has(dm, "konak TA\305\236INDI"));
    ck("konak küçülünce formlar sığdırılır", Has(dm, "sığdır (konak küçüldüyse)"));
    ck("konak ölünce ölü pencere girdisi temizlenir", Has(dm, "g_hosts.erase(g_hosts.begin() + hi);"));
    ck("README: ek panel penceresi YOKTUR", Has(JoinPathA(pd, "README.md"), "ek panel penceresi YOKTUR (v7.8)"));
    ck("README: Panel:VAR = oyun penceresinin içinde", Has(JoinPathA(pd, "README.md"), "KONA\304\236IN (oyun) penceresi \304\260\303\207\304\260NDE y\303\274zer"));
    ck("imza: fw=14 (v7.8 şablonu)", Has(dm, "fw=14"));
    ck("imza: panel=1 + kind=dll", Has(dm, "panel=1") && Has(dm, "kind=dll"));
    // v7.8: DLL'de formlar HER ZAMAN kendi penceresi stilinde (pinned ImGui) —
    // panel ayarı yalnız OS penceresinin NEREDE olduğunu belirler
    ck("Form1.cpp: pinned ImGui ((0,0) + DisplaySize) — DLL'de panel=VAR bile",
       Has(JoinPathA(pd, "Form1.cpp"), "ImGui::SetNextWindowPos(ImVec2(0, 0));") &&
       Has(JoinPathA(pd, "Form1.cpp"), "ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);"));
    ck("Form1.cpp: NoMove/NoResize (OS penceresi sürüklenir, ImGui değil)",
       Has(JoinPathA(pd, "Form1.cpp"), "ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove"));
    ck("Form1.cpp: küçük X → CloseForm (v7.6 davranışı korunur)",
       Has(JoinPathA(pd, "Form1.cpp"), "CloseForm(\"Form1\")"));

    printf("== 2) DLL + Panel: YOK — bağımsız pencereler (v7.7 davranışı) ==\n");
    // dosyayı boz → panel değişince YENİDEN üretildiği de görülsün
    {
        std::string junk = "// KULLANICI DÜZENLEMESİ (eski)\n";
        WriteFileTextA(dm, junk);
    }
    forms::SetPanelApp(false);        // Panel: YOK
    if (!Sync()) return 1;
    ck("dllmain.cpp YENİLENDİ (panel anahtarı imzada)", Has(dm, "static bool g_ownWin = true;"));
    ck("imza: panel=0", Has(dm, "panel=0"));
    ck("v7.7 mimarisi duruyor: HER FORM kendi penceresi", Has(dm, "app.HostFrame = HostFrameCB"));
    ck("README: Panel:YOK = bağımsız pencere (dışarı sürüklenebilir)",
       Has(JoinPathA(pd, "README.md"), "DI\305\236INA da s\303\274r\303\274klenebilir"));
    ck("Panel:YOK'ta kelepçe kodu VAR ama ETKİSİZ (g_ownWin==true)",
       Has(dm, "case WM_MOVING:") && Has(dm, "static bool g_ownWin = true;"));

    printf("== 3) EXE + Panel: VAR regresyonu (main.cpp konak yolu değişmedi) ==\n");
    forms::SetProjectDll(false);      // EXE'ye dön
    forms::SetPanelApp(true);         // Panel: VAR (klasik konak pencere)
    if (!Sync()) return 1;
    std::string mc = JoinPathA(pd, "main.cpp");
    ck("main.cpp üretildi (karşıt dosya temizliği)", FileExistsA(mc) && !FileExistsA(dm));
    ck("EXE Panel:VAR → g_ownWin = false (konak pencere yolu)", Has(mc, "static bool g_ownWin = false;"));
    ck("imza: kind=exe fw=14", Has(mc, "kind=exe") && Has(mc, "fw=14"));
    ck("Form1.cpp (EXE+VAR): YÜZEN stil (pinned SetNextWindowPos YOK)",
       !Has(JoinPathA(pd, "Form1.cpp"), "ImGui::SetNextWindowPos(ImVec2(0, 0));"));

    printf("== 4) v7.7 kapanış çöküşü düzeltmesi DLL şablonunda KORUNDU ==\n");
    forms::SetProjectDll(true);
    if (!Sync()) return 1;
    ck("temizlik sırası: dying → DestroyWindow → DestroyContext",
       Has(dm, "hh->dying = true") && Has(dm, "// 1) PENCERE") && Has(dm, "// 3) IMGUI BA\304\236LAMI"));
    ck("ExitProcess YASAK", !Has(dm, "ExitProcess("));
    ck("PostQuitMessage YOK (işlem bitmez)", !Has(dm, "PostQuitMessage("));

    printf("== SONUÇ: %d PASS / %d FAIL ==\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
