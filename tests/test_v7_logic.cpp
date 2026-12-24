// ============================================================================
//  test_v7_logic.cpp — v7 SDK + Proje Yöneticisi mantık testleri (taşınabilir)
//  Windows gerektirmez: sdkint/projmgr/codegen SDK modu + geçmiş döngüsü.
//  Çalıştır: g++ -std=c++17 -Isrc -o /tmp/test_v7 tests/test_v7_logic.cpp \
//            src/imgod.cpp src/json.cpp src/catalog.cpp src/model.cpp \
//            src/forms.cpp src/theme.cpp src/vsint.cpp src/sdkint.cpp \
//            src/projmgr.cpp src/codegen.cpp src/objstyle.cpp
// ============================================================================
#include "../src/imgod.h"
#include "../src/sdkint.h"
#include "../src/projmgr.h"
#include "../src/vsint.h"
#include "../src/codegen.h"
#include "../src/forms.h"
#include "../src/model.h"
#include <cstdio>
#include <cstdlib>
#include <cassert>
#include <sys/stat.h>

static int g_pass = 0, g_fail = 0;
#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; printf("  [PASS] %s\n", msg); } \
    else      { g_fail++; printf("  [FAIL] %s  (%s:%d)\n", msg, __FILE__, __LINE__); } \
} while (0)

static bool Exists(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0; }
static std::string Slurp(const std::string& p) {
    std::string s; ReadFileTextA(p, s); return s;
}
static bool Contains(const std::string& hay, const char* needle) {
    return hay.find(needle) != std::string::npos;
}

// sahte editör imgui/ paketi (çekirdek + win32/dx11/dx9 backend'leri)
static void MakeFakeEditorSdk(const std::string& dir) {
    MkDirsA(dir);
    WriteFileTextA(JoinPathA(dir, "imgui.h"),
        "#pragma once\n#define IMGUI_VERSION       \"1.91.8\"\n#define IMGUI_VERSION_NUM 19180\n");
    WriteFileTextA(JoinPathA(dir, "imconfig.h"), "#pragma once\n");
    WriteFileTextA(JoinPathA(dir, "imgui_internal.h"), "#pragma once\n");
    for (auto& h : { "imstb_rectpack.h", "imstb_textedit.h", "imstb_truetype.h", "LICENSE.txt" })
        WriteFileTextA(JoinPathA(dir, h), "// stub\n");
    for (auto& c : { "imgui.cpp", "imgui_draw.cpp", "imgui_tables.cpp", "imgui_widgets.cpp", "imgui_demo.cpp" })
        WriteFileTextA(JoinPathA(dir, c), "// core src\n");
    for (auto& f : { "imgui_impl_win32", "imgui_impl_dx11", "imgui_impl_dx9", "imgui_impl_opengl3" }) {
        WriteFileTextA(JoinPathA(dir, std::string(f) + ".cpp"), "// backend src\n");
        WriteFileTextA(JoinPathA(dir, std::string(f) + ".h"), "#pragma once\n");
    }
    WriteFileTextA(JoinPathA(dir, "imgui_impl_opengl3_loader.h"), "#pragma once\n");
}

int main() {
    printf("=== v7 MANTIK TESTLERI ===\n");

    // ---- ortam: APPDATA → sahte kök ----
    std::string tmp = "/tmp/v7test";
    system(("rm -rf " + tmp).c_str());
    MkDirsA(tmp);
    std::string fakeAppdata = JoinPathA(tmp, "Roaming");
    MkDirsA(fakeAppdata);
    setenv("APPDATA", fakeAppdata.c_str(), 1);
    std::string sdkRoot = JoinPathA(fakeAppdata, "imgui_sdk");

    // ---- 1) yerleşim + kurulum ----
    printf("-- sdkint --\n");
    CHECK(sdkint::SdkRoot() == sdkRoot, "SdkRoot = APPDATA/imgui_sdk");
    CHECK(sdkint::EnsureLayout(), "EnsureLayout");
    CHECK(Exists(JoinPathA(sdkRoot, "include/backends")) && Exists(JoinPathA(sdkRoot, "src/backends")) &&
          Exists(JoinPathA(sdkRoot, "lib")) && Exists(JoinPathA(sdkRoot, "editor")),
          "klasor yapisı: include/src/lib/editor + backends");
    CHECK(Exists(JoinPathA(sdkRoot, "lib/build_imgui_lib.bat")), "lib/build_imgui_lib.bat yazildi");
    CHECK(!sdkint::IsInstalled(), "kurulum oncesi: kurulu DEGIL");
    {
        std::string err;
        MakeFakeEditorSdk(JoinPathA(tmp, "editorPkg/imgui"));
        g_exeDirA = JoinPathA(tmp, "editorPkg");     // editör exe yanı = sahte paket
        int n = sdkint::InstallFromEditor(&err);
        CHECK(n > 0, ("InstallFromEditor dosya yazdi (n=" + std::to_string(n) + ")").c_str());
        CHECK(sdkint::IsInstalled(), "kurulum sonrasi: kurulu");
        CHECK(sdkint::Version() == "1.91.8", "Version = 1.91.8");
        CHECK(Exists(JoinPathA(sdkRoot, "include/imgui.h")) &&
              Exists(JoinPathA(sdkRoot, "src/imgui.cpp")) &&
              Exists(JoinPathA(sdkRoot, "src/backends/imgui_impl_win32.cpp")) &&
              Exists(JoinPathA(sdkRoot, "include/backends/imgui_impl_win32.h")) &&
              Exists(JoinPathA(sdkRoot, "include/backends/imgui_impl_opengl3_loader.h")),
              "cekirdek+backend yerlesimi dogru (include/src ayrik)");
    }

    // ---- 2) proje üretimi (VS2019) ----
    printf("-- projmgr: olusturma --\n");
    g_catalog.LoadBuiltin();
    forms::Init();
    // forma birkaç nesne koy — üretilen kod dolu olsun
    {
        forms::ParkActiveToModel();
        int yy = 30;
        for (auto& t : { "Button", "TextBox", "CheckBox" }) {
            Ctrl* c = g_model.Add(t, 20, yy);
            if (c) { c->name = std::string(t) + "1"; c->Set("Text", t); c->w = 120; c->h = 26; }
            yy += 40;
        }
        forms::NewForm("Form1");
    }
    std::string projFolder = JoinPathA(tmp, "Projeler");
    MkDirsA(projFolder);
    {
        projmgr::CreateParams p;
        p.name = "DenemeV7";
        p.folder = projFolder;
        p.vsYear = 2019;
        p.backend = (int)EditorBackend::DX11;
        p.themeId = 0;
        p.openAfter = false;      // test ortamında VS yok — sessiz
        std::string err;
        bool ok = projmgr::CreateProject(p, &err);
        CHECK(ok, ("CreateProject(VS2019) ok" + (ok ? "" : " err=" + err)).c_str());
        std::string pd = JoinPathA(projFolder, "DenemeV7");
        std::string vcx = Slurp(JoinPathA(pd, "DenemeV7.vcxproj"));
        // v7.2: .sln proje klasörünün İÇİNDE (kullanıcı: "sln imgui demo nun içinde olmalı")
        CHECK(Exists(JoinPathA(pd, "DenemeV7.sln")), ".sln uretildi (klasor icinde)");
        CHECK(!Exists(JoinPathA(projFolder, "DenemeV7.sln")), "klasor disinda .sln YOK (v7.2)");
        CHECK(Contains(Slurp(JoinPathA(pd, "DenemeV7.sln")), "# Visual Studio Version 16"),
              "sln basligi VS2019 (Version 16)");
        CHECK(Contains(Slurp(JoinPathA(pd, "DenemeV7.sln")), "\"DenemeV7.vcxproj\""),
              "sln: vcxproj referansi ayni klasorden (v7.2)");
        CHECK(Contains(vcx, "$(ImGuiSdkRoot)"), "vcxproj: ImGuiSdkRoot makrosu var");
        CHECK(Contains(vcx, "$(ImGuiSdkRoot)\\include;$(ImGuiSdkRoot)\\include\\backends"),
              "vcxproj: include dizinleri = SDK include + backends");
        CHECK(Contains(vcx, "$(ImGuiSdkRoot)\\lib"), "vcxproj: lib dizini = SDK lib");
        CHECK(Contains(vcx, "$(ImGuiSdkRoot)\\src\\imgui.cpp"), "vcxproj: SDK kaynagi derleniyor");
        CHECK(Contains(vcx, "$(ImGuiSdkRoot)\\src\\backends\\imgui_impl_dx11.cpp"), "vcxproj: dx11 backend SDK'dan");
        CHECK(Contains(vcx, "<PlatformToolset>v142</PlatformToolset>"), "vcxproj: v142 (VS2019)");
        CHECK(Contains(vcx, "$(APPDATA)\\imgui_sdk"), "vcxproj: koken %APPDATA%");
        CHECK(!Contains(vcx, "imgui\\\\imgui.cpp"), "vcxproj: eski kopya modu yok");
        CHECK(Exists(JoinPathA(pd, "DenemeV7.vcxproj.filters")), ".filters uretildi");
        std::string mc = Slurp(JoinPathA(pd, "main.cpp"));
        CHECK(!Contains(mc, "imgui/backends/imgui_impl_"), "main.cpp: imgui/backends/... kalmadi (SDK modu)");
        CHECK(Contains(mc, "#include \"imgui_impl_win32.h\""), "main.cpp: dogrudan backend basligi");
        CHECK(Exists(JoinPathA(pd, "Forms.info")), "Forms.info (tasarim) projeye gomuldu");
        CHECK(!Exists(JoinPathA(pd, "imgui")), "SDK kopyasi YOK (referans mod)");
        CHECK(Exists(JoinPathA(pd, "fonts/DejaVuSans.ttf")) || !Exists("fonts/DejaVuSans.ttf"),
              "fonts kopya akisi calisti (kaynak varsa)");
        std::string sh = Slurp(JoinPathA(pd, "build_mingw.sh"));
        CHECK(Contains(sh, "$SDK/include") && Contains(sh, "$SDK/src/imgui.cpp"),
              "build_mingw.sh: SDK yollarini kullaniyor");
    }

    // ---- 3) geçmiş ----
    printf("-- projmgr: gecmis --\n");
    CHECK(projmgr::Count() == 1, "gecmiste 1 kayit");
    {
        auto& h = projmgr::History();
        CHECK(h[0].name == "DenemeV7" && h[0].vsYear == 2019, "kayit kimligi dogru");
        std::string js = Slurp(JoinPathA(sdkRoot, "editor/projects.json"));
        CHECK(Contains(js, "DenemeV7") && Contains(js, "vsYear"), "projects.json yazildi (alanlar dolu)");
    }
    // VS2022 projesi → v143 + Version 17
    {
        projmgr::CreateParams p;
        p.name = "IkinciProje";
        p.folder = projFolder;
        p.vsYear = 2022;
        p.backend = (int)EditorBackend::OPENGL3;
        p.openAfter = false;
        std::string err;
        CHECK(projmgr::CreateProject(p, &err), "CreateProject(VS2022)");
        std::string vcx = Slurp(JoinPathA(projFolder, "IkinciProje/IkinciProje.vcxproj"));
        CHECK(Contains(vcx, "<PlatformToolset>v143</PlatformToolset>"), "vcxproj: v143 (VS2022)");
        CHECK(Contains(Slurp(JoinPathA(projFolder, "IkinciProje/IkinciProje.sln")), "# Visual Studio Version 17"),
              "sln basligi VS2022 (Version 17 — klasor icinde)");
        CHECK(Contains(vcx, "imgui_impl_opengl3.cpp"), "vcxproj: opengl3 backend secildi");
        CHECK(projmgr::Count() == 2, "gecmiste 2 kayit");
    }
    // otomatik (seçmedi) → v142
    {
        projmgr::CreateParams p;
        p.name = "Ucuncu";
        p.folder = projFolder;
        p.vsYear = 0;
        p.openAfter = false;
        std::string err;
        CHECK(projmgr::CreateProject(p, &err), "CreateProject(secilmedi=oto)");
        std::string vcx = Slurp(JoinPathA(projFolder, "Ucuncu/Ucuncu.vcxproj"));
        CHECK(Contains(vcx, "<PlatformToolset>v142</PlatformToolset>"), "oto: v142 varsayilan");
        CHECK(projmgr::Count() == 3, "gecmiste 3 kayit");
    }
    // geçerli ad denetimi + çakışma
    {
        projmgr::CreateParams p;
        p.name = "1gecersiz";
        p.folder = projFolder;
        p.openAfter = false;
        std::string err;
        CHECK(!projmgr::CreateProject(p, &err), "sayi ile baslayan ad RED");
        p.name = "DenemeV7";                    // aynı ad → aynı klasör → RED
        CHECK(!projmgr::CreateProject(p, &err), "mevcut proje klasorune cakisma RED");
        CHECK(projmgr::SanitizeName("a b\\c/d") == "a_b_c_d", "sanitize: bolumleri _ yapar");
    }
    // VS açma (ortamda VS yok → zarif başarısız + mesaj)
    // NOT: geçmiş LIFO — en yeni başta: [0]=Ucuncu [1]=IkinciProje [2]=DenemeV7
    {
        std::string err;
        bool ok = projmgr::OpenInVS(projmgr::History()[2], &err);
        CHECK(!ok && !err.empty(), "VS yoksa zarif basarisizlik + hata mesaji");
    }
    // tasarım geri yükleme
    CHECK(projmgr::LoadDesign(projmgr::History()[2]), "LoadDesign: Forms.info yuklendi");
    // tasarımı yeniden yaz
    {
        std::string err;
        CHECK(projmgr::UpdateProject(projmgr::History()[2], &err), "UpdateProject: tasarim yeniden yazildi");
    }
    // silme + diskte kalmayan
    {
        projmgr::Remove(0);                    // en yeni (Ucuncu) — LIFO baş
        CHECK(projmgr::Count() == 2, "Remove: gecisten silindi");
        system(("rm -rf " + JoinPathA(projFolder, "IkinciProje")).c_str());
        projmgr::RemoveMissing();
        CHECK(projmgr::Count() == 1, "RemoveMissing: diskte olmayan temizlendi");
    }
    // yeniden yükleme (kalıcılık)
    {
        projmgr::ReloadHistory();
        CHECK(projmgr::Count() == 1 && projmgr::History()[0].name == "DenemeV7",
              "ReloadHistory: projects.json kalici");
    }

    // ---- 4) VS keşfi (ortamda yok → boş liste) ----
    printf("-- vsint --\n");
    CHECK(vsint::FindInstalledVS().empty(), "Wine-oncesi ortam: kurulu VS listesi bos");
    CHECK(vsint::FindDevenvByYear(2019).empty(), "devenv bulunamadi (bos)");
    {
        std::string err, used;
        CHECK(!vsint::LaunchSolutionInVS(JoinPathA(projFolder, "DenemeV7.sln"), 2019, &used, &err),
              "LaunchSolutionInVS: VS yoksa basarisiz");
        CHECK(!vsint::LaunchSolutionInVS("/yok/boyle.sln", 2019, &used, &err),
              "olmayan sln → basarisiz");
    }

    printf("\n=== SONUC: %d PASS / %d FAIL ===\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
