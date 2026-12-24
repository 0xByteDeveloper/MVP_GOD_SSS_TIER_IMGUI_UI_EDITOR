
#include "../src/imgod.h"
#include "../src/sdkint.h"
#include "../src/projmgr.h"
#include "../src/codegen.h"
#include "../src/forms.h"
#include "../src/model.h"
#include "../src/catalog.h"
#include <cstdio>
#include <cstdlib>
int main(int argc, char** argv) {
    int backend = atoi(argv[1]);
    std::string tmp = "/tmp/v76matrix/b" + std::to_string(backend);
    system(("rm -rf " + tmp).c_str());
    MkDirsA(tmp);
    std::string fa = JoinPathA(tmp, "Roaming");
    MkDirsA(fa);
    setenv("APPDATA", fa.c_str(), 1);
    std::string serr;
    sdkint::InstallFromEditor(&serr);
    g_catalog.LoadBuiltin();
    forms::Init();
    projmgr::CreateParams p;
    p.name = "MProje";
    p.folder = tmp;
    p.vsYear = 2019;
    p.backend = backend;
    p.themeId = 0;
    p.openAfter = false;
    std::string err;
    if (!projmgr::CreateProject(p, &err)) { printf("err=%s\n", err.c_str()); return 1; }
    g_model.formW = 400; g_model.formH = 350;
    g_model.Add("Button", 40, 40);
    forms::NewForm("Form2");
    forms::SwitchTo(1);
    g_model.formW = 300; g_model.formH = 250;
    g_model.Add("TextBox", 30, 30);
    forms::SwitchTo(0);
    forms::SetPanelApp(false);   // Panel: YOK — ağır yol
    g_modelDirty = true;
    std::string st, er;
    if (!projmgr::SyncActiveProject(&st, &er)) { printf("sync err=%s\n", er.c_str()); return 1; }
    printf("OK %s\n", JoinPathA(tmp, "MProje").c_str());
    return 0;
}
