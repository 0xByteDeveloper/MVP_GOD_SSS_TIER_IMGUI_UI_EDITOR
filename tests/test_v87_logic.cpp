// ============================================================================
//  test_v87_logic.cpp — v8.7 UNLOCKRECT ABI KÖK-NEDEN DÜZELTMESİ doğrulamaları
//  (kullanıcı senaryosu: imgod_editor + MSVC v142 x86 Release derlemesi
//   Metin2'de "CRASH 0xC0000005 ip=d3d8.dll+0x2E6CD asama=font-kurulum" —
//   el yapımı MinGW derlemesi ise ÇALIŞIYORDU)
//
//  KÖK NEDEN: IDirect3DTexture8::UnlockRect(UINT Level) ABİ'si this+Level =
//  2 parametredir. v8.4..v8.6 şablonları YALNIZ this gönderiyordu:
//    ((long(__stdcall*)(void*))...[g_scTab->TexUnlock])(tex);     // ← BUG
//  x86 stdcall'da callee "ret 8" yapar (biz 4 bayt ittik) → ESP +4 kayar ve
//  d3d8 yığından ÇÖP Level okur → d3d8.dll İÇİNDE erişim ihlali.
//  GCC/EBP-çerçeveli derlemelerde +4 kayma epilogue'de onarılıyordu (sessiz
//  mayın); MSVC x86 Release (FPO) derlemesinde ÖLÜMCÜLDÜ. x64'te argümanlar
//  register'dan geçtiği için bug görünmezdi (Wine x64 e2e testleri geçiyordu).
//
//    A) UnlockRect artık (tex, 0) — 2 parametre
//    B) Tek-parametre formu KALDIRILDI (regresyon)
//    C) LockRect (5 parametre) ve CreateTexture (8) bozulmadı
//    D) Diğer COM çağrılarının argüman sayıları (Release=1, SetRS=3, ...)
//    E) v8.7 imzaları (başlık, fw=15, README notu)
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
    std::string tmp = "/tmp/v87logic";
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
    p.name = "V87Unlock";
    p.folder = tmp;
    p.vsYear = 2019;
    p.backend = (int)EditorBackend::DX8;      // kullanıcı senaryosu: dx8 + SCENE + DLL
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
    std::string pd = JoinPathA(tmp, "V87Unlock");
    std::string dm = JoinPathA(pd, "dllmain.cpp");

    printf("== A) UnlockRect ABI: this+Level = 2 parametre (v8.7 düzeltmesi) ==\n");
    ck("TexUnlock çağrısı (tex, 0) — Level parametresi gönderilir",
       HAS(dm, "TexUnlock])(tex, 0)"));
    ck("TexUnlock cast'i 2 parametreli: (void*, unsigned)",
       HAS(dm, "long(__stdcall*)(void*, unsigned))(*(void***)tex)[g_scTab->TexUnlock]"));

    printf("== B) tek-parametre formu KALDIRILDI (regresyon) ==\n");
    ck("eski BUG formu YOK: 'TexUnlock])(tex);'",
       NOHAS(dm, "TexUnlock])(tex);"));
    ck("eski BUG cast'i YOK: '(void*))(*(void***)tex)[g_scTab->TexUnlock]'",
       NOHAS(dm, "(void*))(*(void***)tex)[g_scTab->TexUnlock]"));

    printf("== C) komşu çağrılar bozulmadı ==\n");
    ck("LockRect 5 parametre: (tex, 0, &lr, nullptr, 0)",
       HAS(dm, "TexLock])(tex, 0, &lr, nullptr, 0)"));
    ck("LockRect cast'i 5 tipli: (void*, unsigned, ScLockedRect*, const void*, unsigned long)",
       HAS(dm, "void*, unsigned, ScLockedRect*, const void*, unsigned long"));
    ck("CreateTexture 8 parametre (this+7)",
       HAS(dm, "SC_POOL_MANAGED, &tex)"));
    ck("CreateTexture cast'i 8 tipli",
       HAS(dm, "void*, unsigned, unsigned, unsigned, unsigned long, unsigned long, unsigned long, void**"));
    ck("Release tek parametre (this) — font dokusu bırakma yolu",
       HAS(dm, "(*(void***)g_scFontTex)[2])(g_scFontTex)"));

    printf("== D) diğer COM çağrılarının argüman sayıları (ABI denetimi) ==\n");
    ck("SetRenderState 3 (this,State,Value)", HAS(dm, "SetRenderState])(d, st, v)"));
    ck("SetTexture 3 (this,Stage,Tex)", HAS(dm, "SetTexture])(d, st, t)"));
    ck("SetTextureStageState 4 (this,Stage,Type,Value)", HAS(dm, "SetTSS])(d, st, ty, v)"));
    ck("SetViewport 2 (this,Vp)", HAS(dm, "SetViewport])(d, vp)"));
    ck("DrawPrimitiveUP 5 (this,Type,Count,Vtx,Stride)", HAS(dm, "DrawUP])(d, pt, n, vtx, stride)"));
    ck("SetVertexShader 2 (this,Handle)", HAS(dm, "SetVS])(d, h)"));
    ck("SetPixelShader 2 (this,Handle)", HAS(dm, "SetPS])(d, h)"));
    ck("EndScene kancasi 1 (this)", HAS(dm, "typedef long (__stdcall* ScFnEndScene)(void* self);"));

    printf("== E) v8.7 imzaları ==\n");
    ck("SAHNE-DLL v8.8 başlığı (v8.7'den yükseltildi)", HAS(dm, "SAHNE-DLL v8.8"));
    ck("[SAHNE v8.8] yükleyici satırı", HAS(dm, "[SAHNE v8.8]"));
    ck("COKUS RAPORU (v8.8)", HAS(dm, "COKUS RAPORU (v8.8)"));
    ck("fw=15 imzası", HAS(dm, "fw=15"));
    ck("README kök-neden notu (UnlockRect ABI)", HAS(JoinPathA(pd, "README.md"), "UnlockRect"));
    ck("README v8.7 düzeltme notu", HAS(JoinPathA(pd, "README.md"), "v8.7 KOK-NEDEN"));

    printf("\nSONUC: %d PASS, %d FAIL\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
