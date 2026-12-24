// test_v77_e2e.cpp — v7.7 uçtan uca hazırlık: 3 proje üret
//  1) KapanisProje  : EXE + Panel:YOK — "form2'yi kapat, form1'i kapat → TEMİZ
//                     çıkış" senaryosu (imgui_impl_win32.cpp:641 çöküş düzeltmesi)
//  2) VarProje      : EXE + Panel:VAR — konak pencere davranışı
//  3) DllInj        : DLL (Proje: DLL) — enjeksiyon: host_app.exe LoadLibrary ile
//                     yükler; formlar konağın penceresinden BAĞIMSIZ açılır
// Derleme + Wine etkileşimi scripts/v77_e2e.sh'te.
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
    if (Ctrl* b2 = g_model.Add("Button", 60, 130)) { b2->Set("Text", "Form2 KAPAT"); b2->w = 200; b2->h = 44; }
    forms::NewForm("Form2");
    forms::SwitchTo(1);
    g_model.formW = 360; g_model.formH = 300;
    g_model.formProps["ClientSize"] = "360, 300";
    if (Ctrl* tb2 = g_model.Add("TextBox", 60, 60)) { tb2->w = 240; tb2->h = 30; }
    if (Ctrl* lb = g_model.Add("Label", 60, 110)) lb->Set("Text", "Form2 penceresi");
    forms::SwitchTo(0);
}

static void InjectHandlers(const std::string& pd) {
    // düğme adları proje sırasına göre kayabilir (button1/button3...) —
    // WinForms gibi her proje kendi düğmelerine sahiptir; adları MODELDEN oku
    std::string b1 = g_model.ctrls.size() > 0 && g_model.ctrls[0] ? g_model.ctrls[0]->name : "button1";
    std::string b2 = g_model.ctrls.size() > 1 && g_model.ctrls[1] ? g_model.ctrls[1]->name : "button2";
    std::string f1p = JoinPathA(pd, "Form1.cpp"), cur;
    if (!ReadFileTextA(f1p, cur)) { printf("Form1.cpp yok!\n"); exit(1); }
    size_t h = cur.find("void Form1::" + b1 + "_Click() {");
    if (h == std::string::npos) { printf("%s_Click bulunamadi!\n", b1.c_str()); exit(1); }
    size_t e = cur.find("\n}", h);
    cur.replace(h, e - h + 2,
        "void Form1::" + b1 + "_Click() {\n"
        "    IGOD::g_app->ShowForm(\"Form2\");   // kullanicinin kodu (eski IGOD adi — alias derlenir)\n"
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

static bool GenProject(const std::string& tmp, const char* name, bool panelYok, bool dll) {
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
    forms::SetPanelApp(panelYok ? false : true);
    forms::SetProjectDll(dll);
    g_modelDirty = true;
    std::string st, er;
    if (!projmgr::SyncActiveProject(&st, &er)) { printf("sync(%s) err=%s\n", name, er.c_str()); return false; }
    InjectHandlers(JoinPathA(tmp, name));
    return true;
}

int main() {
    std::string tmp = "/tmp/v77e2e";
    system(("rm -rf " + tmp).c_str());
    MkDirsA(tmp);
    std::string fakeAppdata = JoinPathA(tmp, "Roaming");
    MkDirsA(fakeAppdata);
    setenv("APPDATA", fakeAppdata.c_str(), 1);
    std::string serr;
    if (sdkint::InstallFromEditor(&serr) <= 0) { printf("SDK kurulum hatasi: %s\n", serr.c_str()); return 1; }

    if (!GenProject(tmp, "KapanisProje", true,  false)) return 1;   // EXE Panel:YOK
    if (!GenProject(tmp, "VarProje",     false, false)) return 1;   // EXE Panel:VAR
    if (!GenProject(tmp, "DllInj",       true,  true))  return 1;   // DLL (panel etkisiz)
    printf("OK: %s | %s | %s\n",
           JoinPathA(tmp, "KapanisProje").c_str(),
           JoinPathA(tmp, "VarProje").c_str(),
           JoinPathA(tmp, "DllInj").c_str());
    return 0;
}
