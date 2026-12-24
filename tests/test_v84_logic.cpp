// ============================================================================
//  test_v84_logic.cpp — v8.4 MEGA KLASÖR YAPISI + BACKEND BAŞLI DLL ÜRETİMİ
//  (taşınabilir — Wine/Windows GEREKMEZ)
//    A) MegaOutDir / PredictOutput(outDir) / -p:OutDir çift-tersbölü kaçışı
//    B) MakeJobsMega: kullanıcının ALINTILADIĞI yollar birebir:
//         Release\dx8\Ad.dll, Release\dx9\... Release\dx12\Ad.dll
//         Debug\dx8\... Debug\dx12\Ad.dll   (x86 ana klasör, x64 \x64 altında)
//    C) DLL üretimi seçili DX'i kullanır: her backend için dllmain.cpp +
//       .vcxproj içerik doğrulaması (dx8 = özel D3D8 çizeri, backend cpp YOK)
//    D) EXE + DX8 → DX11'e düşer (EXE şablonu yok)
//  Çalıştır: g++ -std=c++17 -Isrc -Iimgui -o /tmp/test_v84 tests/test_v84_logic.cpp $SRC $IMG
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
#include <vector>

static int g_pass = 0, g_fail = 0;
static void ck(const char* msg, bool ok) {
    if (ok) { printf("  [PASS] %s\n", msg); g_pass++; }
    else    { printf("  [FAIL] %s\n", msg); g_fail++; }
}
using namespace buildint;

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
    const std::string SLN = "C:\\Projeler\\ImguimDemo\\ImguimDemo.sln";
    const std::string PN  = "ImguimDemo";

    printf("== A) MegaOutDir / PredictOutput / komut satiri ==\n");
    {
        // kullanıcının alıntıladığı yol: <sln>\Release\dx8\ImguimDemo.dll (x86)
        std::string d8 = MegaOutDir(SLN, "Release", (int)EditorBackend::DX8, false);
        ck("MegaOutDir: Release\\dx8\\ (x86 — kullanıcı yolu)", d8 == "C:\\Projeler\\ImguimDemo\\Release\\dx8\\");
        std::string d8x64 = MegaOutDir(SLN, "Release", (int)EditorBackend::DX8, true);
        ck("MegaOutDir: x64 → \\x64 alt klasörü (çakışma yok)", d8x64 == "C:\\Projeler\\ImguimDemo\\Release\\dx8\\x64\\");
        std::string d12dbg = MegaOutDir(SLN, "Debug", (int)EditorBackend::DX12, false);
        ck("MegaOutDir: Debug\\dx12\\", d12dbg == "C:\\Projeler\\ImguimDemo\\Debug\\dx12\\");

        // PredictOutput outDir ile: <outDir><Ad>.<ext>
        ck("PredictOutput(outDir): Release\\dx8\\ImguimDemo.dll",
           PredictOutput("C:\\x", PN, "Release", "x86", true, d8) ==
           "C:\\Projeler\\ImguimDemo\\Release\\dx8\\ImguimDemo.dll");
        ck("PredictOutput(outDir): Debug\\dx12\\x64\\ImguimDemo.dll",
           PredictOutput("C:\\x", PN, "Debug", "x64", true, d12dbg + "x64\\") ==
           "C:\\Projeler\\ImguimDemo\\Debug\\dx12\\x64\\ImguimDemo.dll");
        // outDir YOK → klasik MSBuild düzeni (toplum/tek etkilenmez)
        ck("PredictOutput(outDir yok): klasik x64 düzeni korunur",
           PredictOutput("C:\\P", PN, "Release", "x64", true) == "C:\\P\\x64\\Release\\ImguimDemo.dll");

        // komut satırı: -p:OutDir="...\dx8\\" — SONDA ÇİFT tersbölüştür (Windows
        // arg ayrıştırıcısında tek \ kapanış tırnağını kaçırırdı)
        BuildJob j;
        j.sln = SLN; j.projectName = PN; j.config = "Release"; j.platform = "x86";
        j.backend = (int)EditorBackend::DX8; j.dll = true; j.outDir = d8;
        std::string c = BuildCommandLine("C:\\MSB\\MSBuild.exe", j);
        ck("komut: -p:OutDir var", c.find("-p:OutDir=") != std::string::npos);
        ck("komut: OutDir değeri tırnaklı",
           c.find("-p:OutDir=\"C:\\Projeler\\ImguimDemo\\Release\\dx8\\\\\"") != std::string::npos);
        BuildJob j2 = j; j2.outDir.clear();
        ck("komut: outDir yoksa -p:OutDir YOK",
           BuildCommandLine("C:\\MSB\\MSBuild.exe", j2).find("-p:OutDir=") == std::string::npos);
    }

    printf("== B) MakeJobsMega — kullanici klasor listesi birebir ==\n");
    {
        bool dg = true;
        auto v = MakeJobsMega(SLN, PN, true, &dg);
        ck("DLL mega: küçülme YOK", !dg);
        ck("DLL mega: 20 iş", v.size() == 20);
        // kullanıcının listesi: Release dx8..dx12, sonra Debug dx8..dx12
        static const int wantBk[10] = { 5, 1, 2, 0, 3,  5, 1, 2, 0, 3 };
        bool order = true;
        for (int g = 0; g < 10; g++) {
            if (v[g * 2].backend != wantBk[g]) order = false;
            if (v[g * 2].config != (g < 5 ? "Release" : "Debug")) order = false;
            if (!v[g * 2].needSync || v[g * 2 + 1].needSync) order = false;
        }
        ck("DLL mega: sıra = Release{dx8..dx12} → Debug{dx8..dx12}, senkron grup başında", order);
        // x86 ana klasöre, x64 alt klasöre
        ck("DLL mega: her grupta x86 ÖNCE (ana klasör = kullanıcı yolu)",
           v[0].platform == "x86" && v[1].platform == "x64");
        // birebir yol denetimi
        ck("birebir: Release\\dx8\\ImguimDemo.dll",
           PredictOutput("", PN, "Release", "x86", true, v[0].outDir) ==
           "C:\\Projeler\\ImguimDemo\\Release\\dx8\\ImguimDemo.dll");
        ck("birebir: Release\\dx9\\ImguimDemo.dll",
           PredictOutput("", PN, "Release", "x86", true, v[2].outDir) ==
           "C:\\Projeler\\ImguimDemo\\Release\\dx9\\ImguimDemo.dll");
        ck("birebir: Release\\dx12\\ImguimDemo.dll",
           PredictOutput("", PN, "Release", "x86", true, v[8].outDir) ==
           "C:\\Projeler\\ImguimDemo\\Release\\dx12\\ImguimDemo.dll");
        ck("birebir: Debug\\dx12\\ImguimDemo.dll",
           PredictOutput("", PN, "Debug", "x86", true, v[18].outDir) ==
           "C:\\Projeler\\ImguimDemo\\Debug\\dx12\\ImguimDemo.dll");
        ck("birebir: Debug\\dx12\\x64\\ImguimDemo.dll (x64 alt klasör)",
           PredictOutput("", PN, "Debug", "x64", true, v[19].outDir) ==
           "C:\\Projeler\\ImguimDemo\\Debug\\dx12\\x64\\ImguimDemo.dll");
        // EXE mega: opengl3 dahil, dx8 hariç
        auto e = MakeJobsMega(SLN, PN, false, &dg);
        bool hasDx8 = false, hasGl = false;
        for (auto& x : e) { if (x.backend == 5) hasDx8 = true; if (x.backend == 4) hasGl = true; }
        ck("EXE mega: 20 iş", e.size() == 20);
        ck("EXE mega: dx8 YOK (EXE şablonu yok), opengl3 VAR", !hasDx8 && hasGl);
    }

    printf("== C) DLL üretimi backend başlı (dx8/dx9/dx10/dx11/dx12) ==\n");
    {
        // proje kur (SDK dahil) — v79 testinin iskeleti
        std::string tmp = "/tmp/v84logic";
        system(("rm -rf " + tmp).c_str());
        MkDirsA(tmp);
        std::string fakeAppdata = JoinPathA(tmp, "Roaming");
        MkDirsA(fakeAppdata);
        setenv("APPDATA", fakeAppdata.c_str(), 1);
        std::string serr;
        if (sdkint::InstallFromEditor(&serr) <= 0) {
            printf("  [FAIL] SDK kurulumu: %s\n", serr.c_str());
            g_fail++;
        }
        g_catalog.LoadBuiltin();
        forms::Init();
        projmgr::CreateParams p;
        p.name = "V84Mega";
        p.folder = tmp;
        p.vsYear = 2019;
        p.backend = 0;
        p.themeId = 0;
        p.openAfter = false;
        std::string err;
        if (!projmgr::CreateProject(p, &err)) { printf("  [FAIL] CreateProject: %s\n", err.c_str()); return 1; }
        g_model.formW = 430; g_model.formH = 460;
        if (Ctrl* b = g_model.Add("Button", 40, 40)) b->Set("Text", "Test");
        forms::SetProjectDll(true);           // DLL hedefi
        std::string pd = JoinPathA(tmp, "V84Mega");
        std::string dm = JoinPathA(pd, "dllmain.cpp");
        std::string vc = JoinPathA(pd, "V84Mega.vcxproj");
        std::string mg = JoinPathA(pd, "build_mingw.sh");

        struct BkCase { int bk; const char* ad; };
        static const BkCase cases[] = {
            { (int)EditorBackend::DX11, "dx11" },
            { (int)EditorBackend::DX9,  "dx9"  },
            { (int)EditorBackend::DX10, "dx10" },
            { (int)EditorBackend::DX12, "dx12" },
            { (int)EditorBackend::DX8,  "dx8"  },
        };
        for (auto& c : cases) {
            // BuildSyncFn'in aynısı: kayıt + ayar → yeniden üret
            if (projmgr::ProjectEntry* ap = projmgr::ActiveProject()) ap->backend = c.bk;
            codegen::g_settings.backend = c.bk;
            std::string st, er;
            bool ok = projmgr::SyncActiveProject(&st, &er);
            char msg[160];
            snprintf(msg, sizeof msg, "%s: senkron OK", c.ad);
            ck(msg, ok);
            if (!ok) { printf("    (err=%s)\n", er.c_str()); continue; }

            snprintf(msg, sizeof msg, "%s: dllmain.cpp üretildi", c.ad);
            ck(msg, FileExistsA(dm));
            snprintf(msg, sizeof msg, "%s: yer tutucu KALMADI (__DLLBK*)", c.ad);
            ck(msg, NOHAS(dm, "__DLLBK__") && NOHAS(dm, "__DLLHOSTBK__") && NOHAS(dm, "__DLLBKINC__"));
            snprintf(msg, sizeof msg, "%s: sabit Bk* arayüzü gömülü (BkHostCreate/BkFrameRender)", c.ad);
            ck(msg, HAS(dm, "BkHostCreate") && HAS(dm, "BkFrameRender") && HAS(dm, "BkGlobalCleanup"));
            snprintf(msg, sizeof msg, "%s: fw=15 imzası (şablon yenileme)", c.ad);
            ck(msg, HAS(dm, "fw=15"));

            if (c.bk == (int)EditorBackend::DX8) {
                ck("dx8: d3d8.dll DİNAMİK yüklenir (LoadLibraryA)", HAS(dm, "LoadLibraryA(\"d3d8.dll\")"));
                ck("dx8: Direct3DCreate8 adresi çözülür", HAS(dm, "\"Direct3DCreate8\""));
                ck("dx8: özel sabit-işlev çizer gömülü (D8DrawIm)", HAS(dm, "D8DrawIm"));
                ck("dx8: font dokusu LockRect=16/UnlockRect=17 ABI (window yolu — her zaman doğru)", HAS(dm, "[16])(tex, 0, &lr") && HAS(dm, "[17])(tex, 0)"));
                ck("dx8: DrawPrimitiveUP=72 vtable çağrısı", HAS(dm, "[72])(d, pt, n, vtx, stride)"));
                ck("dx8: ImGui DX11 backend'ine BAĞLI DEĞİL", NOHAS(dm, "imgui_impl_dx11"));
                ck("dx8: vcxproj'ta backend cpp YOK (özel çizer dllmain'de)",
                   NOHAS(vc, "imgui_impl_dx11.cpp") && NOHAS(vc, "imgui_impl_dx9.cpp") &&
                   NOHAS(vc, "imgui_impl_dx10.cpp") && NOHAS(vc, "imgui_impl_dx12.cpp"));
                ck("dx8: import kütüphanesi GEREKMEZ (d3d8.lib YOK — dinamik)",
                   NOHAS(vc, "d3d8.lib"));
                ck("dx8: imgui_impl_win32.cpp DERLENİR (girdi katmanı)", HAS(vc, "imgui_impl_win32.cpp"));
                ck("dx8: mingw betiği backend cpp olmadan kurulu", HAS(mg, "imgui_impl_win32.cpp") && NOHAS(mg, "imgui_impl_dx8.cpp"));
            } else {
                const char* impl = c.bk == (int)EditorBackend::DX9  ? "imgui_impl_dx9.cpp"
                                 : c.bk == (int)EditorBackend::DX10 ? "imgui_impl_dx10.cpp"
                                 : c.bk == (int)EditorBackend::DX12 ? "imgui_impl_dx12.cpp"
                                                                    : "imgui_impl_dx11.cpp";
                const char* initFn = c.bk == (int)EditorBackend::DX9  ? "ImGui_ImplDX9_Init"
                                   : c.bk == (int)EditorBackend::DX10 ? "ImGui_ImplDX10_Init"
                                   : c.bk == (int)EditorBackend::DX12 ? "ImGui_ImplDX12_Init"
                                                                      : "ImGui_ImplDX11_Init";
                snprintf(msg, sizeof msg, "%s: vcxproj %s derler", c.ad, impl);
                ck(msg, HAS(vc, impl));
                snprintf(msg, sizeof msg, "%s: dllmain %s çağırır", c.ad, initFn);
                ck(msg, HAS(dm, initFn));
                if (c.bk == (int)EditorBackend::DX12) {
                    ck("dx12: flip modeli takas zinciri (FLIP_DISCARD)", HAS(dm, "DXGI_SWAP_EFFECT_FLIP_DISCARD"));
                    ck("dx12: SRV ayırıcı geri çağrısı (InitInfo API)", HAS(dm, "SrvDescriptorAllocFn"));
                    ck("dx12: komut listesi + çit altyapısı", HAS(dm, "CreateCommandList") && HAS(dm, "CreateFence"));
                }
            }
        }

        printf("== D) EXE + DX8 → DX11'e düşer (EXE şablonu yok) ==\n");
        forms::SetProjectDll(false);
        if (projmgr::ProjectEntry* ap = projmgr::ActiveProject()) ap->backend = (int)EditorBackend::DX8;
        codegen::g_settings.backend = (int)EditorBackend::DX8;
        std::string st2, er2;
        ck("EXE+dx8: senkron OK", projmgr::SyncActiveProject(&st2, &er2));
        std::string mc = JoinPathA(pd, "main.cpp");
        ck("EXE+dx8: main.cpp üretildi (dllmain değil)", FileExistsA(mc));
        ck("EXE+dx8: DX11 şablonuna düştü (D3D11CreateDeviceAndSwapChain)", HAS(mc, "D3D11CreateDeviceAndSwapChain"));
        ck("EXE+dx8: d3d8 çizeri main.cpp'te YOK", NOHAS(mc, "D8DrawIm"));
        ck("EXE+dx8: vcxproj dx11 kütüphaneleri", HAS(vc, "d3d11.lib") && NOHAS(vc, "d3d8.lib"));
    }

    printf("\nSONUÇ: %d PASS / %d FAIL\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
