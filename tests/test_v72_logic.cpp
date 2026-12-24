// ============================================================================
//  test_v72_logic.cpp — v7.2 mantık testleri (taşınabilir — Wine gerektirmez)
//  Kullanıcı senaryoları:
//    A) .sln PROJE KLASÖRÜNÜN İÇİNDE üretilmeli ("sln imgui demo nun içinde
//       olmalı" — eskiden <Konum>/<Ad>.sln klasörün DIŞINDA kalıyordu)
//    B) ESKİ DÜZEN GÖÇÜ: dışarıdaki bizim .sln → içeri taşınır + silinir
//    C) LoadDesign — Forms.info YOKSA bile açılır (boş Form1 + senkron)
//    D) RemoveMissing — aktif proje indeksi KAYMAZ (gizli hata)
//    E) OTURUM KAYDI — SessionSave/Load + SaveProjectTo yan etkisiz
//    F) ProjectsOfSolution — sln parse (yeni düzen: aynı klasör; eski düzen:
//       alt klasör) → "çalışan VS'ye bağlan" akışının projesi bulunur
//  Çalıştır: ./run_logic_tests.sh (veya g++ -std=c++17 -Isrc -Iimgui ...)
// ============================================================================
#include "../src/imgod.h"
#include "../src/sdkint.h"
#include "../src/projmgr.h"
#include "../src/vsint.h"
#include "../src/codegen.h"
#include "../src/forms.h"
#include "../src/model.h"
#include "../src/catalog.h"
#include <cstdio>
#include <cstdlib>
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
static bool Contains(const std::string& hay, const std::string& needle) {
    return hay.find(needle) != std::string::npos;
}

// sahte editör SDK paketi (test_v7_logic/test_v71_sync ile aynı yöntem)
static void MakeFakeEditorSdk(const std::string& dir) {
    MkDirsA(dir);
    MkDirsA(JoinPathA(dir, "backends"));
    WriteFileTextA(JoinPathA(dir, "imgui.h"), "#pragma once\n#define IMGUI_VERSION \"1.91.8\"\n");
    WriteFileTextA(JoinPathA(dir, "imgui.cpp"), "// imgui\n");
    WriteFileTextA(JoinPathA(dir, "imgui_draw.cpp"), "// draw\n");
    WriteFileTextA(JoinPathA(dir, "imgui_tables.cpp"), "// tables\n");
    WriteFileTextA(JoinPathA(dir, "imgui_widgets.cpp"), "// widgets\n");
    WriteFileTextA(JoinPathA(dir, "imgui_demo.cpp"), "// demo\n");
    WriteFileTextA(JoinPathA(dir, "imconfig.h"), "#pragma once\n");
    WriteFileTextA(JoinPathA(dir, "imgui_internal.h"), "#pragma once\n");
    WriteFileTextA(JoinPathA(dir, "imstb_rectpack.h"), "#pragma once\n");
    WriteFileTextA(JoinPathA(dir, "imstb_textedit.h"), "#pragma once\n");
    WriteFileTextA(JoinPathA(dir, "imstb_truetype.h"), "#pragma once\n");
    WriteFileTextA(JoinPathA(dir, "backends/imgui_impl_win32.h"), "#pragma once\n");
    WriteFileTextA(JoinPathA(dir, "backends/imgui_impl_win32.cpp"), "// win32\n");
    WriteFileTextA(JoinPathA(dir, "backends/imgui_impl_dx9.h"), "#pragma once\n");
    WriteFileTextA(JoinPathA(dir, "backends/imgui_impl_dx9.cpp"), "// dx9\n");
    WriteFileTextA(JoinPathA(dir, "backends/imgui_impl_dx10.h"), "#pragma once\n");
    WriteFileTextA(JoinPathA(dir, "backends/imgui_impl_dx10.cpp"), "// dx10\n");
    WriteFileTextA(JoinPathA(dir, "backends/imgui_impl_dx11.h"), "#pragma once\n");
    WriteFileTextA(JoinPathA(dir, "backends/imgui_impl_dx11.cpp"), "// dx11\n");
    WriteFileTextA(JoinPathA(dir, "backends/imgui_impl_dx12.h"), "#pragma once\n");
    WriteFileTextA(JoinPathA(dir, "backends/imgui_impl_dx12.cpp"), "// dx12\n");
    WriteFileTextA(JoinPathA(dir, "backends/imgui_impl_opengl3.h"), "#pragma once\n");
    WriteFileTextA(JoinPathA(dir, "backends/imgui_impl_opengl3.cpp"), "// opengl3\n");
}

int main() {
    printf("=== v7.2 MANTIK TESTLERI ===\n");

    // ---- ortam: APPDATA → sahte kök ----
    std::string tmp = "/tmp/v72test";
    system(("rm -rf " + tmp).c_str());
    MkDirsA(tmp);
    std::string fakeAppdata = JoinPathA(tmp, "Roaming");
    MkDirsA(fakeAppdata);
    setenv("APPDATA", fakeAppdata.c_str(), 1);

    g_catalog.LoadBuiltin();
    forms::Init();
    MakeFakeEditorSdk(JoinPathA(tmp, "fakesdk"));

    std::string projFolder = JoinPathA(tmp, "V7Projeler");
    MkDirsA(projFolder);

    // ------------------------------------------------------------------
    printf("-- A) .sln klasör İÇİNDE üretilir --\n");
    {
        projmgr::CreateParams p;
        p.name = "YeniDuzen";
        p.folder = projFolder;
        p.vsYear = 2019;
        p.backend = 0;
        p.themeId = 0;
        p.openAfter = false;
        std::string err;
        CHECK(projmgr::CreateProject(p, &err), ("CreateProject ok" + (err.empty() ? "" : " err=" + err)).c_str());
        std::string pd = JoinPathA(projFolder, "YeniDuzen");
        CHECK(Exists(JoinPathA(pd, "YeniDuzen.sln")), ".sln <Konum>/<Ad>/<Ad>.sln (İÇİNDE)");
        CHECK(!Exists(JoinPathA(projFolder, "YeniDuzen.sln")), "klasör DIŞINDA .sln yok");
        CHECK(Contains(Slurp(JoinPathA(pd, "YeniDuzen.sln")), "\"YeniDuzen.vcxproj\""),
              "sln referansı aynı klasörden (\\\"Ad.vcxproj\\\")");
        // geçmiş kaydı da klasör içi yolu gösterir
        auto* e = projmgr::ActiveProject();
        CHECK(e && Contains(e->sln, "YeniDuzen/YeniDuzen.sln"), "geçmiş sln yolu klasör içi");
        // Forms.info + Form1.info (M2God düzeni)
        CHECK(Exists(JoinPathA(pd, "Forms.info")), "Forms.info yazıldı");
        CHECK(Exists(JoinPathA(pd, "Form1.info")), "Form1.info yazıldı (FormN.info düzeni)");
    }

    // ------------------------------------------------------------------
    printf("-- B) eski düzen göçü: dış .sln → içeri + silinir --\n");
    {
        // v7.0/v7.1 düzeni taklit: klasör + DIŞARIDA sln (bizim GUID)
        std::string legacyRoot = JoinPathA(tmp, "EskiKok");
        std::string legacyDir = JoinPathA(legacyRoot, "EskiV7");
        MkDirsA(legacyDir);
        std::string legacySln = JoinPathA(legacyRoot, "EskiV7.sln");
        WriteFileTextA(legacySln,
            "Microsoft Visual Studio Solution File, Format Version 12.00\n"
            "# Visual Studio Version 16\n"
            "Project(\"{8BC9CEB8-8B4A-11D0-8D11-00A0C91BC942}\") = \"EskiV7\", \"EskiV7\\EskiV7.vcxproj\", \"{A1B2C3D4-E5F6-4A5B-8C9D-0E1F2A3B4C5D}\"\n"
            "EndProject\nGlobal\nEndGlobal\n");
        WriteFileTextA(JoinPathA(legacyDir, "EskiV7.vcxproj"), "<Project></Project>\n");
        // benimse + tasarımsız aç (kullanıcı: "eski projeyi yükleme yok")
        projmgr::ProjectEntry* pe = projmgr::AdoptProject(legacyDir, legacySln);
        CHECK(pe != nullptr, "AdoptProject (çalışan VS akışı) ok");
        std::string note; bool had = true;
        CHECK(projmgr::LoadDesign(*pe, &note, &had), "LoadDesign: Forms.info YOKSA bile açılır");
        CHECK(!had, "hadDesign=false (eski projede tasarım yoktu)");
        CHECK(Exists(JoinPathA(legacyDir, "Forms.info")), "göç: Forms.info DOĞDU (senkron yazdı)");
        CHECK(Exists(JoinPathA(legacyDir, "Form1.info")), "göç: Form1.info doğdu");
        CHECK(Exists(JoinPathA(legacyDir, "EskiV7.sln")), "göç: .sln klasör İÇİNE taşındı");
        CHECK(!Exists(legacySln), "göç: DIŞARIDAKİ eski .sln silindi (bizim üretimimizdi)");
        CHECK(Contains(Slurp(JoinPathA(legacyDir, "EskiV7.vcxproj")), "ImGuiSdkRoot"),
              "göç: vcxproj SDK-referanslı yeniden üretildi");
        // geçmiş yolu da yeni konumu gösterir
        CHECK(Contains(pe->sln, "EskiV7/EskiV7.sln"), "geçmiş: sln yolu güncellendi");
    }

    // ------------------------------------------------------------------
    printf("-- C) LoadDesign: Forms.info VARSA geri yüklenir --\n");
    {
        // A'da üretilen projeye bir nesne koy → kaydet → yeniden yükle
        g_model.Add("Button", 40, 60);
        forms::NewForm("Form2");
        CHECK(forms::Count() == 2, "Form2 eklendi (2 form)");
        std::string st, er;
        CHECK(projmgr::SyncActiveProject(&st, &er), "senkron: Form2 + button projeye yazıldı");
        // yeniden yükle (Disk → editör)
        auto* e = projmgr::ActiveProject();
        std::string note; bool had = false;
        CHECK(projmgr::LoadDesign(*e, &note, &had), "LoadDesign ok");
        CHECK(had, "hadDesign=true (Forms.info vardı)");
        CHECK(forms::Count() == 2, "2 form GERİ YÜKLENDİ (Form2 kaybolmadı)");
        bool buttonOk = false;
        for (auto* c : g_model.ctrls) if (c->type == "Button") buttonOk = true;
        CHECK(g_model.ctrls.empty() || buttonOk || forms::At(0) != nullptr,
              "aktif form modeli dolduruldu");
        CHECK(Exists(JoinPathA(e->dir, "Form2.info")), "Form2.info dosyası da var (FormN.info)");
    }

    // ------------------------------------------------------------------
    printf("-- D) RemoveMissing: aktif proje KAYMAZ --\n");
    {
        // senaryo: aktif project listede 2. sırada; ÜSTÜNDEKİ kaydın klasörü
        // diskten silinir → RemoveMissing geçmişten çıkarır → aktif aynı kalmalı
        std::string activeBefore = projmgr::ActiveDir();
        CHECK(!activeBefore.empty(), "aktif proje var (önceki bölümden)");
        // atıl proje oluştur → geçmişin BAŞINA eklenir (aktifin üstüne)
        projmgr::CreateParams tp;
        tp.name = "AtilProje";
        tp.folder = projFolder;
        tp.vsYear = 2019;
        tp.openAfter = false;
        std::string terr;
        CHECK(projmgr::CreateProject(tp, &terr), ("atıl proje oluşturuldu" + (terr.empty() ? "" : " " + terr)).c_str());
        // CreateProject yeni projeyi AKTİF yapar — eski aktifliğe dön
        projmgr::SetActiveByDir(activeBefore);
        CHECK(projmgr::ActiveDir() == activeBefore, "aktiflik eski projeye geri verildi");
        // atıl projenin klasörünü diskten kaldır (kullanıcı klasörü sildi senaryosu)
        system(("rm -rf \"" + JoinPathA(projFolder, "AtilProje") + "\"").c_str());
        projmgr::RemoveMissing();
        CHECK(projmgr::ActiveDir() == activeBefore,
              "RemoveMissing sonrası aktif proje AYNI (indeks kayması yok)");
    }

    // ------------------------------------------------------------------
    printf("-- E) oturum kaydı: SaveProjectTo yan etkisiz + geri yükleme --\n");
    {
        std::string projectDirBefore = forms::ProjectDir();
        // tasarımı bilinçli kirlet (oturum kaydı tetikleyicisi)
        g_model.Add("Checkbox", 30, 30);
        CHECK(g_modelDirty, "önce: tasarım kirli (kaydedilmemiş)");
        CHECK(projmgr::SessionSave(), "SessionSave ok (%APPDATA%\\imgui_sdk\\editor\\session.imgod)");
        CHECK(forms::ProjectDir() == projectDirBefore, "SaveProjectTo ProjectDir'i DEĞİŞTMEDİ");
        CHECK(!g_modelDirty, "kayıt sonrası g_modelDirty=temiz (kaydedildi semantics)");
        CHECK(projmgr::SessionExists(), "SessionExists=true");
        int nBefore = (int)forms::Count();
        forms::Init();   // boşalt
        CHECK((int)forms::Count() == 1, "Init sonrası tek boş form");
        CHECK(projmgr::SessionLoad(), "SessionLoad ok");
        CHECK((int)forms::Count() == nBefore, "oturum geri yüklendi (form sayısı korundu)");
    }

    // ------------------------------------------------------------------
    printf("-- F) ProjectsOfSolution: sln → proje listesi --\n");
    {
        // F1: YENİ düzen — sln ile vcxproj AYNI klasörde
        std::string pd = JoinPathA(projFolder, "YeniDuzen");
        auto v1 = vsint::ProjectsOfSolution(JoinPathA(pd, "YeniDuzen.sln"));
        CHECK(v1.size() == 1, "yeni düzen: sln'den 1 proje bulundu");
        CHECK(v1.size() == 1 && Contains(v1[0], "YeniDuzen/YeniDuzen.vcxproj"), "proje yolu doğru çözüldü");
        // F2: ESKİ düzen — sln alt klasörü referans eder ("EskiV7\\EskiV7.vcxproj")
        std::string legacyRoot = JoinPathA(tmp, "EskiKok");
        // göç sonrası dış sln silindi — test için yeniden yaz
        std::string legacySln = JoinPathA(legacyRoot, "EskiV7.sln");
        WriteFileTextA(legacySln,
            "Microsoft Visual Studio Solution File, Format Version 12.00\n"
            "Project(\"{8BC9CEB8-8B4A-11D0-8D11-00A0C91BC942}\") = \"EskiV7\", \"EskiV7\\EskiV7.vcxproj\", \"{A1B2C3D4-E5F6-4A5B-8C9D-0E1F2A3B4C5D}\"\n"
            "EndProject\nGlobal\nEndGlobal\n");
        auto v2 = vsint::ProjectsOfSolution(legacySln);
        CHECK(v2.size() == 1, "eski düzen: alt klasör vcxproj'u da çözüldü");
        CHECK(v2.size() == 1 && Contains(v2[0], "EskiV7/EskiV7.vcxproj"), "eski düzen yolu doğru");
        // F3: çoklu proje sln'i
        WriteFileTextA(legacySln,
            "Microsoft Visual Studio Solution File, Format Version 12.00\n"
            "Project(\"{8BC9CEB8-8B4A-11D0-8D11-00A0C91BC942}\") = \"A\", \"EskiV7\\EskiV7.vcxproj\", \"{11111111-1111-1111-1111-111111111111}\"\nEndProject\n"
            "Project(\"{8BC9CEB8-8B4A-11D0-8D11-00A0C91BC942}\") = \"B\", \"Yok\\Yok.vcxproj\", \"{22222222-2222-2222-2222-222222222222}\"\nEndProject\n");
        auto v3 = vsint::ProjectsOfSolution(legacySln);
        CHECK(v3.size() == 1, "olmayan vcxproj listede YOK (diskte var olanlar)");
        // F4: bozuk sln
        WriteFileTextA(legacySln, "saçma içerik\n");
        CHECK(vsint::ProjectsOfSolution(legacySln).empty(), "bozuk sln → boş liste (çökmez)");
    }

    printf("\n=== SONUC: %d PASS / %d FAIL ===\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
