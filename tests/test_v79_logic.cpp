// test_v79_logic.cpp — v7.9 mantık testleri:
//  1) DLL (Panel: VAR ve YOK): F9 → Panel VAR/YOK ÇALIŞMA ANINDA geçiş kodu
//     dllmain.cpp'te (GetAsyncKeyState(VK_F9) kenar tetikleme + g_modeReq +
//     imod_mode() export + VAR→YOK koparma + YOK→VAR yeniden bağlama)
//  2) F9 okuması render döngüsünün ERKEN ÇIKIŞINDAN (tüm formlar gizliyken)
//     ÖNCEDEDİR → INSERT ile gizliyken de mod değişir
//  3) EXE regresyonu: main.cpp'te F9 YOKTUR ("dll'ler için sadece")
//  4) fw göçü: v7.8 dllmain.cpp (fw=7) senkronda otomatik fw=12 + F9'a yükselir
//  5) Editör alt-tab ışınlanma düzeltmesi (kaynak düzeyi):
//     canvas::CancelDrag + WM_KILLFOCUS bağlantısı + kare güvenliği +
//     geçerli fare konumu koruması + selftest kancaları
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
static std::string Slurp(const std::string& f) {
    std::string t;
    ReadFileTextA(f, t);
    return t;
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
    forms::SetPanelApp(panelYok ? false : true);
    forms::SetProjectDll(true);
}

int main() {
    std::string tmp = "/tmp/v79logic";
    system(("rm -rf " + tmp).c_str());
    MkDirsA(tmp);
    std::string fakeAppdata = JoinPathA(tmp, "Roaming");
    MkDirsA(fakeAppdata);
    setenv("APPDATA", fakeAppdata.c_str(), 1);
    std::string serr;
    if (sdkint::InstallFromEditor(&serr) <= 0) { printf("SDK kurulum hatasi: %s\n", serr.c_str()); return 1; }

    printf("== 1) DLL + Panel: VAR — F9 çalışma anında VAR/YOK geçiş kodu ==\n");
    SetupProject(tmp, "V79PanelVar", false);
    if (!Sync()) return 1;
    std::string pd = JoinPathA(tmp, "V79PanelVar");
    std::string dm = JoinPathA(pd, "dllmain.cpp");
    ck("dllmain.cpp üretildi", FileExistsA(dm));
    ck("başlangıç modu: Panel:VAR → g_ownWin = false", Has(dm, "static bool g_ownWin = false;"));
    ck("F9 okuma (GetAsyncKeyState, kenar tetikleme)", Has(dm, "GetAsyncKeyState(VK_F9)") && Has(dm, "f9Prev"));
    ck("F9 + imod_mode() isteği birleşik (g_modeReq)", Has(dm, "bool wantMode = (f9 && !f9Prev) || InterlockedExchange(&g_modeReq, 0) != 0;"));
    ck("çalışma anında mod değişimi (g_ownWin = !g_ownWin)", Has(dm, "g_ownWin = !g_ownWin;"));
    ck("VAR→YOK: formlar KONAKTAN KOPAR (GWLP_HWNDPARENT=0)", Has(dm, "SetWindowLongPtrW(hh->hwnd, GWLP_HWNDPARENT, 0);"));
    ck("VAR→YOK: görev çubuğu düğmesi geri (WS_EX_APPWINDOW)", Has(dm, "ex | WS_EX_APPWINDOW"));
    ck("VAR→YOK: izleme durur (g_hostWnd = nullptr)", Slurp(dm).find("g_hostWnd = nullptr;                   // konak izlemeyi bırak") != std::string::npos);
    ck("YOK→VAR: konak araması ANINDA tetiklenir (g_hostTryT = 0)", Has(dm, "g_hostTryT = 0;"));
    ck("owned yapılınca WS_EX_APPWINDOW TEMİZLENİR (görev çubuğuna düşmez)",
       Slurp(dm).find("ex2 & ~WS_EX_APPWINDOW") != std::string::npos);
    ck("imod_mode() dışa açılır (F9 ile aynı iş)", Has(dm, "imod_mode()"));
    {
        // F9 okuması, 'tüm formlar kapalı' erken çıkışından ÖNCE olmalı —
        // INSERT ile gizliyken de mod geçişi çalışsın
        std::string t = Slurp(dm);
        size_t a = t.find("bool wantMode =");
        size_t b = t.find("if (!app.AnyVisible()) {");
        ck("F9, erken çıkıştan ÖNCE okunur (gizliyken de geçer)", a != std::string::npos && b != std::string::npos && a < b);
    }
    ck("imza: fw=15 (güncel çerçeve)", Has(dm, "fw=15"));
    ck("README: F9 belgeli", Has(JoinPathA(pd, "README.md"), "F9 tusu (v7.9)"));
    ck("README: imod_mode() belgeli", Has(JoinPathA(pd, "README.md"), "imod_mode()"));

    printf("== 2) DLL + Panel: YOK — aynı F9 kodu (başlangıç modu farkı yalnız) ==\n");
    forms::SetPanelApp(false);
    if (!Sync()) return 1;
    ck("başlangıç modu: Panel:YOK → g_ownWin = true", Has(dm, "static bool g_ownWin = true;"));
    ck("F9 kodu YOK modunda da VAR (başlangıç ne olursa)", Has(dm, "GetAsyncKeyState(VK_F9)"));
    ck("imza: panel=0 kind=dll fw=15", Has(dm, "panel=0") && Has(dm, "kind=dll") && Has(dm, "fw=15"));

    printf("== 3) EXE regresyonu — F9 YOKTUR (\"dll'ler için sadece\") ==\n");
    forms::SetProjectDll(false);
    forms::SetPanelApp(true);
    if (!Sync()) return 1;
    std::string mc = JoinPathA(pd, "main.cpp");
    ck("main.cpp üretildi (dllmain.cpp temizlendi)", FileExistsA(mc) && !FileExistsA(dm));
    ck("EXE main.cpp'te F9 YOK", !Has(mc, "VK_F9"));
    ck("EXE main.cpp'te imod_mode YOK", !Has(mc, "imod_mode"));
    ck("EXE imzası da fw=15 (güncel çerçeve)", Has(mc, "fw=15"));

    printf("== 4) fw göçü — v7.8 dllmain.cpp (fw=7) otomatik F9'a yükselir ==\n");
    forms::SetProjectDll(true);
    forms::SetPanelApp(true);
    if (!Sync()) return 1;
    {
        // eski (v7.8) dosya taklidi: fw=7 imzalı — senkron yenilemeli
        std::string cur = Slurp(dm);
        size_t sp = cur.find("fw=15");
        if (sp == std::string::npos) { ck("fw=12 imza bulundu (değiştirmek için)", false); return 1; }
        std::string old = cur;
        old.replace(sp, 4, "fw=7");
        WriteFileTextA(dm, old);
    }
    if (!Sync()) return 1;
    ck("eski fw → fw=15: dosya YENİLENDİ (F9 geldi)", Has(dm, "fw=15") && Has(dm, "GetAsyncKeyState(VK_F9)"));

    printf("== 5) Editör: alt-tab ışınlanma düzeltmesi (kaynak düzeyi) ==\n");
    std::string csrc = "src/canvas.cpp", hsrc = "src/canvas.h", esrc = "src/editor_main.cpp", usrc = "src/ui_editor.cpp";
    ck("canvas.cpp: CancelDrag() tanımı", Has(csrc, "void CancelDrag()"));
    ck("canvas.h: CancelDrag bildirimi", Has(hsrc, "void CancelDrag();"));
    ck("editor_main.cpp: WM_KILLFOCUS → CancelDrag", Has(esrc, "case WM_KILLFOCUS:") && Has(esrc, "canvas::CancelDrag();"));
    ck("canvas.cpp: kare güvenliği (kaçan bırakma → iptal)", Has(csrc, "KAÇIRILAN BIRAKMA güvenliği"));
    ck("canvas.cpp: sürükleme yalnız GEÇERLİ fare konumunda (katman 3)",
       Has(csrc, "s_dragBody && mpOk && ImGui::IsMouseDown(0)"));
    ck("ui_editor.cpp: selftest kancaları mousedown/killfocus", Has(usrc, "cmd == \"mousedown\"") && Has(usrc, "cmd == \"killfocus\""));

    printf("== SONUÇ: %d PASS / %d FAIL ==\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
