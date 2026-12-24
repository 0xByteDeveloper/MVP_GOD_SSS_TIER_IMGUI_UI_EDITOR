// test_v76_e2e.cpp — v7.6 UÇTAN UCA: Panel:YOK projesi üret (Form1+Form2,
// kullanıcının ShowForm kodu) → derleme + Wine çalıştırma scripts/v76_e2e.sh'te.
#include "../src/imgod.h"
#include "../src/sdkint.h"
#include "../src/projmgr.h"
#include "../src/codegen.h"
#include "../src/forms.h"
#include "../src/model.h"
#include "../src/catalog.h"
#include <cstdio>
#include <cstdlib>

int main() {
    std::string tmp = "/tmp/v76e2e";
    system(("rm -rf " + tmp).c_str());
    MkDirsA(tmp);
    std::string fakeAppdata = JoinPathA(tmp, "Roaming");
    MkDirsA(fakeAppdata);
    setenv("APPDATA", fakeAppdata.c_str(), 1);

    std::string serr;
    int n = sdkint::InstallFromEditor(&serr);
    if (n <= 0) { printf("SDK kurulum hatasi: %s\n", serr.c_str()); return 1; }

    g_catalog.LoadBuiltin();
    forms::Init();
    projmgr::CreateParams p;
    p.name = "YokProje";
    p.folder = tmp;
    p.vsYear = 2019;
    p.backend = 0;      // DX11
    p.themeId = 0;      // ImGui Dark
    p.openAfter = false;
    std::string err;
    if (!projmgr::CreateProject(p, &err)) { printf("CreateProject err=%s\n", err.c_str()); return 1; }

    // Form1: 480x420 — button1 "Form2 Aç" (kullanıcının senaryosu) + button2 + TextBox
    g_model.formW = 480; g_model.formH = 420;
    g_model.formProps["ClientSize"] = "480, 420";
    if (Ctrl* b1 = g_model.Add("Button", 60, 60))  { b1->Set("Text", "Form2 A\303\247");  b1->w = 200; b1->h = 44; }
    if (Ctrl* b2 = g_model.Add("Button", 60, 130)) { b2->Set("Text", "Form2 KAPAT"); b2->w = 200; b2->h = 44; }
    if (Ctrl* tb = g_model.Add("TextBox", 60, 200)) { tb->w = 300; tb->h = 30; }

    // Form2: 360x300 — TextBox + etiket
    forms::NewForm("Form2");
    forms::SwitchTo(1);
    g_model.formW = 360; g_model.formH = 300;
    g_model.formProps["ClientSize"] = "360, 300";
    if (Ctrl* tb2 = g_model.Add("TextBox", 60, 60)) { tb2->w = 240; tb2->h = 30; }
    if (Ctrl* lb = g_model.Add("Label", 60, 110)) lb->Set("Text", "Form2 penceresi");
    forms::SwitchTo(0);

    // v7.6: Panel: YOK — her form kendi penceresinde
    forms::SetPanelApp(false);
    g_modelDirty = true;
    std::string st, er;
    if (!projmgr::SyncActiveProject(&st, &er)) { printf("sync err=%s\n", er.c_str()); return 1; }

    std::string pd = JoinPathA(tmp, "YokProje");
    // kullanıcı gövdeleri: button1 = kullanıcının OLDUĞU GİBİ kodu (eski IGOD adıyla!)
    {
        std::string f1p = JoinPathA(pd, "Form1.cpp"), cur;
        ReadFileTextA(f1p, cur);
        size_t h = cur.find("void Form1::button1_Click() {");
        if (h == std::string::npos) { printf("button1_Click bulunamadi!\n"); return 1; }
        size_t e = cur.find("\n}", h);
        cur.replace(h, e - h + 2,
            "void Form1::button1_Click() {\n"
            "    IGOD::g_app->ShowForm(\"Form2\");   // kullanicinin kodu (eski IGOD adi — alias derlenir)\n"
            "}");
        h = cur.find("void Form1::button2_Click() {");
        e = cur.find("\n}", h);
        cur.replace(h, e - h + 2,
            "void Form1::button2_Click() {\n"
            "    IMOD::g_app->HideForm(\"Form2\");   // Form2 penceresi gizlenir (Form1 a\303\247\304\261k kal\304\261r)\n"
            "}");
        WriteFileTextA(f1p, cur);
    }
    printf("OK: %s\n", pd.c_str());
    return 0;
}
