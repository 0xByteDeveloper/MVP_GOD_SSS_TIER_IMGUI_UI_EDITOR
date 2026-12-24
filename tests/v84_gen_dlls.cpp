// ============================================================================
//  v84_gen_dlls.cpp — her backend için DLL projesi ÜRET ve dllmain.cpp'yi
//  klasörlere kopyala (gerçek derleme scripts/v84_compile_dlls.sh yapar).
//  v84 mantık testinin iskeletiyle aynı akış.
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

int main(int argc, char** argv) {
    std::string outRoot = argc > 1 ? argv[1] : "/tmp/v84gen";
    std::string tmp = outRoot + "_work";
    system(("rm -rf " + tmp).c_str());
    system(("rm -rf " + outRoot).c_str());
    MkDirsA(tmp);
    std::string fakeAppdata = JoinPathA(tmp, "Roaming");
    MkDirsA(fakeAppdata);
    setenv("APPDATA", fakeAppdata.c_str(), 1);
    std::string serr;
    if (sdkint::InstallFromEditor(&serr) <= 0) { printf("SDK hatasi: %s\n", serr.c_str()); return 1; }
    g_catalog.LoadBuiltin();
    forms::Init();
    projmgr::CreateParams p;
    p.name = "V84Dll";
    p.folder = tmp;
    p.vsYear = 2019;
    p.backend = 0;
    p.themeId = 0;
    p.openAfter = false;
    std::string err;
    if (!projmgr::CreateProject(p, &err)) { printf("CreateProject: %s\n", err.c_str()); return 1; }
    g_model.formW = 430; g_model.formH = 460;
    if (Ctrl* b = g_model.Add("Button", 40, 40)) b->Set("Text", "Test");
    if (Ctrl* t = g_model.Add("TextBox", 40, 100)) t->w = 200;
    forms::NewForm("Form2");
    forms::SwitchTo(1);
    if (Ctrl* b2 = g_model.Add("Button", 20, 20)) b2->Set("Text", "Form2");
    forms::SwitchTo(0);
    forms::SetProjectDll(true);              // DLL hedefi
    // Panel: SCENE'li bir de üret (sahne bloğu + backend bloğu BİRLİKTE derlenmeli)
    bool sceneToo = argc > 2 && std::string(argv[2]) == "scene";
    if (sceneToo) forms::SetPanelScene(true);

    struct BkCase { int bk; const char* ad; };
    static const BkCase cases[] = {
        { (int)EditorBackend::DX8,  "dx8"  },
        { (int)EditorBackend::DX9,  "dx9"  },
        { (int)EditorBackend::DX10, "dx10" },
        { (int)EditorBackend::DX11, "dx11" },
        { (int)EditorBackend::DX12, "dx12" },
    };
    std::string pd = JoinPathA(tmp, "V84Dll");
    for (auto& c : cases) {
        if (projmgr::ProjectEntry* ap = projmgr::ActiveProject()) ap->backend = c.bk;
        codegen::g_settings.backend = c.bk;
        std::string st, er;
        if (!projmgr::SyncActiveProject(&st, &er)) { printf("%s senkron HATA: %s\n", c.ad, er.c_str()); return 1; }
        std::string dst = JoinPathA(outRoot, c.ad);
        MkDirsA(dst);
        std::string cmd = "cp \"" + JoinPathA(pd, "dllmain.cpp") + "\" \"" + JoinPathA(dst, "dllmain.cpp") + "\"";
        cmd += " && cp \"" + JoinPathA(pd, "Global.h") + "\" \"" + JoinPathA(dst, "Global.h") + "\"";
        cmd += " && cp \"" + JoinPathA(pd, "Form1.cpp") + "\" \"" + JoinPathA(dst, "Form1.cpp") + "\"";
        cmd += " && cp \"" + JoinPathA(pd, "Form1.h") + "\" \"" + JoinPathA(dst, "Form1.h") + "\"";
        cmd += " && cp \"" + JoinPathA(pd, "Form2.cpp") + "\" \"" + JoinPathA(dst, "Form2.cpp") + "\"";
        cmd += " && cp \"" + JoinPathA(pd, "Form2.h") + "\" \"" + JoinPathA(dst, "Form2.h") + "\"";
        cmd += " && cp -r \"" + JoinPathA(pd, "fonts") + "\" \"" + JoinPathA(dst, "fonts") + "\" 2>/dev/null";
        cmd += " && cp \"" + JoinPathA(pd, "build_mingw.sh") + "\" \"" + JoinPathA(dst, "build_mingw.sh") + "\"";
        cmd += " && cp \"" + JoinPathA(pd, "V84Dll.vcxproj") + "\" \"" + JoinPathA(dst, "V84Dll.vcxproj") + "\"";
        if (system(cmd.c_str()) != 0) { printf("%s kopyalama HATA\n", c.ad); return 1; }
        printf("URETILEN: %s\n", c.ad);
    }
    // SDK'yi de outRoot'a bağla (derleme betiği APPDATA'ya bakar — ortamı
    // sürücüden ayarlarız; burada sadece kopya bırakalım)
    printf("TAMAM: %s\n", outRoot.c_str());
    return 0;
}
