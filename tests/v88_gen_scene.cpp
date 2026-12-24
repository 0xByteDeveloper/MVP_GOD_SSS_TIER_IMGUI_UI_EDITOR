// v88_gen_scene.cpp — ImguimDemo_v8.8 sahne DLL projesini editörün KENDİ
// projmgr'iyle üret (kullanıcının izlediği yolun aynısı: DX8 + Panel: SCENE)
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

int main(int argc, char** argv) {
    std::string tmp = argc > 1 ? argv[1] : "/tmp/v88scene";
    system(("rm -rf " + tmp).c_str());
    MkDirsA(tmp);
    std::string fakeAppdata = JoinPathA(tmp, "Roaming");
    MkDirsA(fakeAppdata);
    setenv("APPDATA", fakeAppdata.c_str(), 1);
    std::string serr;
    if (sdkint::InstallFromEditor(&serr) <= 0) { printf("SDK: %s\n", serr.c_str()); return 1; }
    g_catalog.LoadBuiltin();
    forms::Init();
    projmgr::CreateParams p;
    p.name = "ImguimDemo";
    p.folder = tmp;
    p.vsYear = 2019;
    p.backend = (int)EditorBackend::DX8;      // Metin2 native
    p.themeId = 0;
    p.openAfter = false;
    std::string err;
    if (!projmgr::CreateProject(p, &err)) { printf("CreateProject: %s\n", err.c_str()); return 1; }
    g_model.formW = 430; g_model.formH = 460;
    if (Ctrl* b = g_model.Add("Button", 40, 40)) { b->Set("Text", "Buton1"); b->Set("Width", "120"); }
    if (Ctrl* t = g_model.Add("TextBox", 40, 100)) { t->Set("Text", "Metin"); t->w = 200; }
    if (Ctrl* c = g_model.Add("Checkbox", 40, 150)) c->Set("Text", "Secenek");
    forms::NewForm("Form2");
    forms::SwitchTo(1);
    g_model.formW = 300; g_model.formH = 200;
    if (Ctrl* b2 = g_model.Add("Button", 30, 30)) b2->Set("Text", "Form2 ac/kapa");
    forms::SwitchTo(0);
    forms::SetProjectDll(true);
    forms::SetPanelScene(true);               // Panel: SCENE — Metin2 senaryosu
    std::string st, er;
    if (!projmgr::SyncActiveProject(&st, &er)) { printf("Sync: %s | %s\n", st.c_str(), er.c_str()); return 1; }
    printf("OK: %s/ImguimDemo\n", tmp.c_str());
    return 0;
}
