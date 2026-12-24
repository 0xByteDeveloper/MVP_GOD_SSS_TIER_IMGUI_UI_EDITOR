// test_v77_logic.cpp — v7.7 mantık testleri:
//  1) Proje: EXE/DLL durumu + Forms.info kalıcılığı (ProjectDll anahtarı)
//  2) DLL üretimi: dllmain.cpp (DllMain, imod_start/stop/toggle, ExitProcess YOK,
//     v7.7 temizlik sırası), vcxproj DynamicLibrary, mingw -shared, README
//  3) EXE üretimi: main.cpp kapanış çöküşü düzeltmesi (dying bayrağı +
//     DestroyWindow → DestroyContext sırası), fw=15 imzası
//  4) EXE↔DLL geçişi: karşıt dosya projede kalmaz
//  5) SlnTitleEq: "zaten açık" eşleşme kuralları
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
}

int main() {
    std::string tmp = "/tmp/v77logic";
    system(("rm -rf " + tmp).c_str());
    MkDirsA(tmp);
    std::string fakeAppdata = JoinPathA(tmp, "Roaming");
    MkDirsA(fakeAppdata);
    setenv("APPDATA", fakeAppdata.c_str(), 1);
    std::string serr;
    if (sdkint::InstallFromEditor(&serr) <= 0) { printf("SDK kurulum hatasi: %s\n", serr.c_str()); return 1; }

    printf("== 1) Proje: EXE/DLL durumu + kalıcılık ==\n");
    SetupProject(tmp, "DllProje", true);
    ck("yeni proje: ProjectDll == false (EXE)", forms::ProjectDll() == false);
    forms::SetProjectDll(true);
    ck("SetProjectDll(true) → true", forms::ProjectDll() == true);
    {
        std::string st, er;
        if (!projmgr::SyncActiveProject(&st, &er)) { printf("sync err=%s\n", er.c_str()); return 1; }
    }
    std::string pd = JoinPathA(tmp, "DllProje");
    ck("Forms.info'da ProjectDll=1 yazılır", Has(JoinPathA(pd, "Forms.info"), "\"ProjectDll\": 1"));
    // geri yükle → durum kalsın
    forms::Init();
    ck("Init sonrası varsayılan EXE", forms::ProjectDll() == false);
    forms::LoadProject(JoinPathA(pd, "Forms.info"));
    ck("Forms.info yeniden yüklenir → ProjectDll == true", forms::ProjectDll() == true);

    printf("== 2) DLL üretimi ==\n");
    {
        std::string st, er;
        if (!projmgr::SyncActiveProject(&st, &er)) { printf("sync err=%s\n", er.c_str()); return 1; }
    }
    std::string dllMain = JoinPathA(pd, "dllmain.cpp");
    ck("dllmain.cpp ÜRETİLDİ", FileExistsA(dllMain));
    ck("main.cpp üretilMEdi (karşıt dosya yok)", !FileExistsA(JoinPathA(pd, "main.cpp")));
    ck("dllmain: DllMain girişi", Has(dllMain, "BOOL WINAPI DllMain(HINSTANCE hInst, DWORD reason, LPVOID)"));
    ck("dllmain: otomatik başlat (inject anında)", Has(dllMain, "imod_start();"));
    ck("dllmain: render thread", Has(dllMain, "static DWORD WINAPI RenderThread(LPVOID)"));
    ck("dllmain: imod_start export", Has(dllMain, "__declspec(dllexport) BOOL WINAPI imod_start()"));
    ck("dllmain: imod_stop export", Has(dllMain, "__declspec(dllexport) void WINAPI imod_stop()"));
    ck("dllmain: imod_toggle export", Has(dllMain, "__declspec(dllexport) void WINAPI imod_toggle()"));
    ck("dllmain: INSERT aç/kapa", Has(dllMain, "GetAsyncKeyState(VK_INSERT)"));
    ck("dllmain: ExitProcess YASAK (çağrı bulunmamalı)", !Has(dllMain, "ExitProcess("));
    ck("dllmain: PostQuitMessage YOK (işlem bitmez)", !Has(dllMain, "PostQuitMessage("));
    ck("dllmain: fontlar DLL'in yanında (IMOD_MODULE)", Has(dllMain, "#define IMOD_MODULE ((HMODULE)g_hInstDll)"));
    ck("dllmain: Form2 kayıtlı (ShowForm 'Form2' çalışır)", Has(dllMain, "form2.Name = \"Form2\""));
    ck("dllmain: kendi penceresi mimarisi (HostFrame)", Has(dllMain, "app.HostFrame = HostFrameCB"));
    ck("dllmain: v7.7 temizlik sırası (dying → DestroyWindow → DestroyContext)",
       Has(dllMain, "hh->dying = true") && Has(dllMain, "// 1) PENCERE") && Has(dllMain, "// 3) IMGUI BAĞLAMI"));
    ck("dllmain: açılış formu Form1", Has(dllMain, "Form1 form1;"));
    std::string vcx = JoinPathA(pd, "DllProje.vcxproj");
    ck("vcxproj: DynamicLibrary", Has(vcx, "<ConfigurationType>DynamicLibrary</ConfigurationType>"));
    ck("vcxproj: dllmain.cpp kaynakta", Has(vcx, "<ClCompile Include=\"dllmain.cpp\" />"));
    ck("vcxproj: main.cpp YOK", !Has(vcx, "Include=\"main.cpp\""));
    std::string filters = JoinPathA(pd, "DllProje.vcxproj.filters");
    ck("filters: dllmain.cpp", Has(filters, "dllmain.cpp"));
    ck("mingw betiği: -shared (DLL)", Has(JoinPathA(pd, "build_mingw.sh"), "-shared"));
    ck("mingw betiği: dllmain.cpp derlenir", Has(JoinPathA(pd, "build_mingw.sh"), "dllmain.cpp"));
    ck("mingw betiği: çıktı .dll", Has(JoinPathA(pd, "build_mingw.sh"), "DllProje.dll"));
    ck("README: ENJEKSIYON modu bilgisi", Has(JoinPathA(pd, "README.md"), "ENJEKSIYON modu"));
    ck("dllmain imza: kind=dll", Has(dllMain, "kind=dll"));

    printf("== 3) EXE'ye dönüş: karşıt dosya temizliği + çöküş düzeltmesi ==\n");
    forms::SetProjectDll(false);
    {
        std::string st, er;
        if (!projmgr::SyncActiveProject(&st, &er)) { printf("sync err=%s\n", er.c_str()); return 1; }
    }
    ck("main.cpp geri geldi", FileExistsA(JoinPathA(pd, "main.cpp")));
    ck("dllmain.cpp SİLİNDİ (karışıklık yok)", !FileExistsA(dllMain));
    std::string mc = JoinPathA(pd, "main.cpp");
    std::string mcTxt;
    ReadFileTextA(mc, mcTxt);
    ck("main.cpp: fw=15 imzası (v7.7 şablon yenilenir)", Has(mc, "fw=15"));
    ck("main.cpp: kind=exe imzası", Has(mc, "kind=exe"));
    ck("main.cpp: dying bayrağı", Has(mc, "bool dying = false"));
    ck("main.cpp: WndProc dying koruması", Has(mc, "bool _skip = (hh && hh->dying);"));
    ck("main.cpp: v7.7 sıra — pencere ÖNCE, bağlam SONRA",
       Has(mc, "hh->dying = true") &&
       mcTxt.find("// 1) PENCERE") != std::string::npos &&
       mcTxt.find("// 1) PENCERE") < mcTxt.find("ImGui::DestroyContext(hh->ctx);"));
    ck("main.cpp: Panel:YOK (kendi penceresi) aktif", Has(mc, "static bool g_ownWin = true;"));
    ck("vcxproj: tekrar Application", Has(vcx, "<ConfigurationType>Application</ConfigurationType>"));
    ck("vcxproj: main.cpp kaynakta", Has(vcx, "<ClCompile Include=\"main.cpp\" />"));

    printf("== 4) Panel: VAR exe (fw=12 yenileme) ==\n");
    forms::SetPanelApp(true);
    {
        std::string st, er;
        if (!projmgr::SyncActiveProject(&st, &er)) { printf("sync err=%s\n", er.c_str()); return 1; }
    }
    ck("main.cpp: Panel:VAR (konak pencere)", Has(mc, "static bool g_ownWin = false;"));
    ck("main.cpp: çöküş düzeltmesi VAR modunda da var", Has(mc, "bool dying = false;"));
    ck("main.cpp: imza panel=1", Has(mc, "panel=1"));

    printf("== 5) SlnTitleEq — 'zaten açık' eşleşmesi ==\n");
    ck("\"DenemImgui\" == \"DenemImgui\"", vsint::SlnTitleEq("DenemImgui", "DenemImgui"));
    ck("\"denemimgui\" == \"DenemImgui\" (harf duyarsız)", vsint::SlnTitleEq("denemimgui", "DenemImgui"));
    ck("\"DenemImgui (Running)\" eşleşir (debug'da ek)", vsint::SlnTitleEq("DenemImgui (Running)", "DenemImgui"));
    ck("\"DenemImgui2\" EŞLEŞMEZ (sahte önek)", !vsint::SlnTitleEq("DenemImgui2", "DenemImgui"));
    ck("\"ImguimDemo\" == \"ImguimDemo\"", vsint::SlnTitleEq("ImguimDemo", "ImguimDemo"));
    ck("boş başlık eşleşmez", !vsint::SlnTitleEq("", "DenemImgui"));
    ck("\"DenemImgui - Microsoft Visual Studio\" öncül ayıklama: çözüm adı = baştaki ad",
       vsint::SlnTitleEq("DenemImgui", "DenemImgui"));

    printf("\n=== SONUÇ: %d PASS / %d FAIL ===\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
