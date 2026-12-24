// test_v80_e2e.cpp — v8.0 uçtan uca hazırlık: 3 DLL projesi üret
//  1) DllScene    : DLL + Panel: SCENE — formlar OYUNUN SAHNESİNDE çizilir
//                   (lpd3d gibi: API tespiti + exe-desen cihaz bulma +
//                    EndScene vtable kancası; F9 = SAHNE <-> DIŞARIDA)
//  2) DllPanelVar : DLL + Panel: VAR — regresyon (v7.8/v7.9 davranışı KORUNMALI)
//  3) DllPanelYok : DLL + Panel: YOK — regresyon (v7.7 davranışı KORUNMALI)
// Derleme + Wine etkileşimi scripts/v80_e2e.sh'te.
#include "../src/imgod.h"
#include "../src/sdkint.h"
#include "../src/projmgr.h"
#include "../src/codegen.h"
#include "../src/forms.h"
#include "../src/model.h"
#include "../src/catalog.h"
#include <cstdio>
#include <cstdlib>

static void MakeForms(const char* button1Text) {
    g_model.formW = 480; g_model.formH = 420;
    g_model.formProps["ClientSize"] = "480, 420";
    if (Ctrl* b1 = g_model.Add("Button", 60, 60))  { b1->Set("Text", button1Text); b1->w = 200; b1->h = 44; }
    if (Ctrl* b2 = g_model.Add("Button", 60, 130)) { b2->Set("Text", "Form2 A\303\247/KAPAT"); b2->w = 200; b2->h = 44; }
    if (Ctrl* tb = g_model.Add("TextBox", 60, 200)) { tb->w = 240; tb->h = 30; }
    forms::NewForm("Form2");
    forms::SwitchTo(1);
    g_model.formW = 360; g_model.formH = 300;
    g_model.formProps["ClientSize"] = "360, 300";
    if (Ctrl* tb2 = g_model.Add("TextBox", 60, 60)) { tb2->w = 240; tb2->h = 30; }
    if (Ctrl* lb = g_model.Add("Label", 60, 110)) lb->Set("Text", "Form2 sahne penceresi");
    forms::SwitchTo(0);
}

static void InjectHandlers(const std::string& pd) {
    std::string b1 = g_model.ctrls.size() > 0 && g_model.ctrls[0] ? g_model.ctrls[0]->name : "button1";
    std::string b2 = g_model.ctrls.size() > 1 && g_model.ctrls[1] ? g_model.ctrls[1]->name : "button2";
    std::string f1p = JoinPathA(pd, "Form1.cpp"), cur;
    if (!ReadFileTextA(f1p, cur)) { printf("Form1.cpp yok!\n"); exit(1); }
    size_t h = cur.find("void Form1::" + b1 + "_Click() {");
    if (h == std::string::npos) { printf("%s_Click bulunamadi!\n", b1.c_str()); exit(1); }
    size_t e = cur.find("\n}", h);
    cur.replace(h, e - h + 2,
        "void Form1::" + b1 + "_Click() {\n"
        "    IMOD::g_app->ShowForm(\"Form2\");   // kullanicinin kodu\n"
        "}");
    h = cur.find("void Form1::" + b2 + "_Click() {");
    if (h == std::string::npos) { printf("%s_Click bulunamadi!\n", b2.c_str()); exit(1); }
    e = cur.find("\n}", h);
    cur.replace(h, e - h + 2,
        "void Form1::" + b2 + "_Click() {\n"
        "    IMOD::g_app->HideForm(\"Form2\");\n"
        "}");
    WriteFileTextA(f1p, cur);
}

static bool GenProject(const std::string& tmp, const char* name, int panel, bool dll) {
    // panel: 0=VAR 1=YOK 2=SCENE (yalnız dll'de anlamlı)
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
    if (!projmgr::CreateProject(p, &err)) { printf("CreateProject(%s) err=%s\n", name, err.c_str()); return false; }
    MakeForms("Form2 A\303\247");
    forms::SetProjectDll(dll);
    forms::SetPanelApp(panel != 1);         // VAR (varsayılan) / YOK
    forms::SetPanelScene(panel == 2);       // v8.0: SCENE
    g_modelDirty = true;
    std::string st, er;
    if (!projmgr::SyncActiveProject(&st, &er)) { printf("sync(%s) err=%s\n", name, er.c_str()); return false; }
    InjectHandlers(JoinPathA(tmp, name));
    return true;
}

int main() {
    std::string tmp = "/tmp/v80e2e";
    system(("rm -rf " + tmp).c_str());
    MkDirsA(tmp);
    std::string fakeAppdata = JoinPathA(tmp, "Roaming");
    MkDirsA(fakeAppdata);
    setenv("APPDATA", fakeAppdata.c_str(), 1);
    std::string serr;
    if (sdkint::InstallFromEditor(&serr) <= 0) { printf("SDK kurulum hatasi: %s\n", serr.c_str()); return 1; }

    if (!GenProject(tmp, "DllScene",    2, true))  return 1;   // DLL + Panel: SCENE (v8.0)
    if (!GenProject(tmp, "DllPanelVar", 0, true))  return 1;   // DLL + Panel: VAR (regresyon)
    if (!GenProject(tmp, "DllPanelYok", 1, true))  return 1;   // DLL + Panel: YOK (regresyon)

    // ---- doğrulamalar ----
    int bad = 0;
    // 1) Forms.info'da PanelScene anahtarı
    {
        std::string fi; ReadFileTextA(JoinPathA(tmp, "DllScene/Forms.info"), fi);
        if (fi.find("PanelScene") == std::string::npos) { printf("HATA: Forms.info'ta PanelScene yok\n"); bad++; }
        else if (fi.find("\"PanelScene\":1") == std::string::npos && fi.find("\"PanelScene\": 1") == std::string::npos) { printf("HATA: PanelScene 1 degil\n"); bad++; }
    }
    // 2) dllmain.cpp'te sahne bloğu + F9 sahne gövdesi
    {
        std::string dm; ReadFileTextA(JoinPathA(tmp, "DllScene/dllmain.cpp"), dm);
        if (dm.find("SAHNE Y") == std::string::npos)      { printf("HATA: sahne yukleyici bloğu yok\n"); bad++; }
        if (dm.find("mod=DISARIDA") == std::string::npos) { printf("HATA: F9 sahne govdesi yok\n"); bad++; }
        if (dm.find("__SCENEBLOCK__") != std::string::npos) { printf("HATA: __SCENEBLOCK__ genisletilmemis\n"); bad++; }
        if (dm.find("Direct3DCreate") != std::string::npos) { printf("HATA: d3d8 importu var (olmamali)\n"); bad++; }
        if (dm.find("g_sceneMode") == std::string::npos)  { printf("HATA: g_sceneMode yok\n"); bad++; }
    }
    // 3) Form1.cpp'te Floating dalı (sahne + pencere iki görünüm)
    {
        std::string f1; ReadFileTextA(JoinPathA(tmp, "DllScene/Form1.cpp"), f1);
        if (f1.find("IMOD::g_app->Floating") == std::string::npos) { printf("HATA: Form1.cpp'te Floating dali yok\n"); bad++; }
    }
    // 4) regresyon projelerinde sahne YOK
    {
        std::string dv; ReadFileTextA(JoinPathA(tmp, "DllPanelVar/dllmain.cpp"), dv);
        std::string dy; ReadFileTextA(JoinPathA(tmp, "DllPanelYok/dllmain.cpp"), dy);
        // g_sceneMode HER DLL sablonunda vardir (sahte DLL'lerde hep false — davranis v7.9 ile ayni);
        // olmamasi gereken: SAHNE YUKLEYICI bloğu + F9 sahne govdesi.
        if (dv.find("SAHNE Y") != std::string::npos)  { printf("HATA: PanelVar'da sahne bloğu var (OLMAMALI)\n"); bad++; }
        if (dv.find("mod=DISARIDA") != std::string::npos) { printf("HATA: PanelVar'da F9 sahne govdesi var (OLMAMALI)\n"); bad++; }
        if (dv.find("g_ownWin = !g_ownWin") == std::string::npos) { printf("HATA: PanelVar'da v7.9 F9 govdesi yok\n"); bad++; }
        if (dv.find("g_sceneMode = __SCENESTART__") != std::string::npos) { printf("HATA: PanelVar'da SCENESTART genisletilmemis\n"); bad++; }
        if (dv.find("g_sceneMode = false") == std::string::npos) { printf("HATA: PanelVar'da g_sceneMode=false olmali (sahte)\n"); bad++; }
        if (dy.find("SAHNE Y") != std::string::npos) { printf("HATA: PanelYok'da sahne bloğu var (OLMAMALI)\n"); bad++; }
        if (dy.find("mod=DISARIDA") != std::string::npos) { printf("HATA: PanelYok'da F9 sahne govdesi var (OLMAMALI)\n"); bad++; }
        if (dy.find("g_ownWin = !g_ownWin") == std::string::npos) { printf("HATA: PanelYok'da v7.9 F9 govdesi yok\n"); bad++; }
        if (dy.find("g_sceneMode = false") == std::string::npos) { printf("HATA: PanelYok'da g_sceneMode=false olmali (sahte)\n"); bad++; }
    }
    if (bad) { printf("DOGRULAMA HATALARI: %d\n", bad); return 1; }
    printf("OK: %s/DllScene | %s/DllPanelVar | %s/DllPanelYok\n",
           JoinPathA(tmp, "DllScene").c_str(),
           JoinPathA(tmp, "DllPanelVar").c_str(),
           JoinPathA(tmp, "DllPanelYok").c_str());
    return 0;
}
