// ============================================================================
//  test_v82_logic.cpp — v8.2 DERLEME MERKEZİ mantık testleri (taşınabilir —
//  Wine/Windows GEREKMEZ; saf işlevler: kuyruk kurma, etiket, çıktı yolu
//  tahmini, komut satırı, özet ayrıştırma, mega küçülmesi)
//  Çalıştır: g++ -std=c++17 -Isrc -Iimgui -o /tmp/test_v82 tests/test_v82_logic.cpp <src'ler>
// ============================================================================
#include "../src/buildint.h"
#include "../src/imgod.h"
#include <cstdio>
#include <string>
#include <vector>
#include <sys/stat.h>

static int g_pass = 0, g_fail = 0;
#define CHECK(cond, msg) do { \
    if (cond) { printf("  [PASS] %s\n", msg); g_pass++; } \
    else      { printf("  [FAIL] %s\n", msg); g_fail++; } \
} while (0)

using namespace buildint;

int main() {
    printf("== v8.2 Derleme Merkezi — mantık testleri ==\n");

    const std::string SLN = "C:\\Projeler\\Denem\\Denem.sln";
    const std::string PN  = "Denem";

    // ---- 1) DERLE (tek): seçime göre 1 iş ----
    {
        auto j = MakeJobsSingle(SLN, PN, /*backend=1 DX9*/ 1, /*x64*/ true, /*release*/ false, /*dll*/ false);
        CHECK(j.size() == 1, "DERLE: tek iş");
        CHECK(j[0].config == "Debug" && j[0].platform == "x64", "DERLE: Debug|x64 seçime göre");
        CHECK(j[0].backend == 1, "DERLE: seçilen DX (DX9) işe geçti");
        CHECK(j[0].needSync, "DERLE: ilk iş öncesi senkron (tasarım garantisi)");
        auto j2 = MakeJobsSingle(SLN, PN, 4, false, true, true);
        CHECK(j2[0].config == "Release" && j2[0].platform == "x86" && j2[0].dll,
              "DERLE: Release|x86 + DLL bayrağı");
    }

    // ---- 2) TOPLU DERLE: x64/x86 × Release/Debug = 4 iş ----
    {
        auto v = MakeJobsToplu(SLN, PN, 0, false);
        CHECK(v.size() == 4, "TOPLU: 4 iş (x64,x86 × Release,Debug)");
        bool seen[2][2] = {};
        for (auto& j : v) {
            int p = (j.platform == "x64") ? 0 : 1;
            int c = (j.config == "Release") ? 0 : 1;
            seen[p][c] = true;
        }
        CHECK(seen[0][0] && seen[0][1] && seen[1][0] && seen[1][1],
              "TOPLU: 4 kombinasyonun HEPSİ var (x64-Rel, x64-Dbg, x86-Rel, x86-Dbg)");
        CHECK(v[0].needSync && !v[1].needSync && !v[2].needSync && !v[3].needSync,
              "TOPLU: yalnız ilk iş senkronlu (gereksiz üretim yok)");
        // sıra: Release önce (kullanıcı sırası: "x64 x32 release, debug")
        CHECK(v[0].config == "Release" && v[0].platform == "x64", "TOPLU: sıra Release|x64 ile başlar");
        CHECK(v[2].config == "Debug"  && v[2].platform == "x64", "TOPLU: Debug|x64 üçüncü");
    }

    // ---- 3) MEGA DERLE (EXE): 5 motor × 4 = 20 iş, HER DX KENDİ KLASÖRÜNE (v8.4) ----
    {
        bool dg = false;
        auto v = MakeJobsMega(SLN, PN, /*dll*/ false, &dg);
        CHECK(!dg, "MEGA (EXE): küçülme YOK");
        CHECK(v.size() == 20, "MEGA (EXE): 20 iş (5 motor × 4)");
        int  count[6] = {};
        int  syncs = 0;
        for (auto& j : v) { count[j.backend]++; if (j.needSync) syncs++; }
        bool all4 = true;
        for (int b : {1, 2, 0, 3, 4}) if (count[b] != 4) all4 = false;
        CHECK(all4, "MEGA: her motor tam 4 iş (dx9,dx10,dx11,dx12,opengl3)");
        CHECK(syncs == 10, "MEGA: 10 senkron (5 motor × 2 tip grubu başı)");
        // sıra (v8.4): Release bloğu önce — DX9→DX10→DX11→DX12→OpenGL3, her DX'te x86→x64
        CHECK(v[0].config == "Release" && v[0].platform == "x86" && v[0].backend == 1,
              "MEGA: ilk iş Release|dx9|x86 (kullanıcı klasör düzeni)");
        CHECK(v[1].platform == "x64", "MEGA: x64 x86'dan SONRA (alt klasör)");
        CHECK(v[2].backend == 2 && v[4].backend == 0 && v[6].backend == 3 && v[8].backend == 4,
              "MEGA: motor sırası DX9→DX10→DX11→DX12→OpenGL3 (2'li gruplar)");
        CHECK(v[10].config == "Debug", "MEGA: Debug bloğu Release'ten SONRA (kullanıcı listesi)");
        CHECK(v[0].outDir.find("\\Release\\dx9\\") != std::string::npos,
              "MEGA: outDir Release\\dx9\\");
        CHECK(v[19].outDir.find("\\Debug\\opengl3\\x64\\") != std::string::npos,
              "MEGA: son iş outDir Debug\\opengl3\\x64\\");
    }

    // ---- 4) MEGA (DLL): dx8..dx12 × 4 = 20 iş — KULLANICI TANIMI (v8.4) ----
    {
        bool dg = false;
        auto v = MakeJobsMega(SLN, PN, /*dll*/ true, &dg);
        CHECK(!dg, "MEGA (DLL): küçülme YOK (v8.4: kısıt kalktı)");
        CHECK(v.size() == 20, "MEGA (DLL): 20 iş (dx8..dx12 × Release/Debug × x86/x64)");
        // kullanıcının ALINTILADIĞI yollar birebir: Release\dx8\Ad.dll ... Debug\dx12\Ad.dll
        std::string want0 = MegaOutDir(SLN, "Release", 5 /*DX8*/, false) + PN + ".dll";
        CHECK(PredictOutput("C:\\x", PN, "Release", "x86", true, v[0].outDir) == want0,
              "MEGA (DLL): ilk çıktı = Release\\dx8\\<Ad>.dll (x86)");
        CHECK(v[0].outDir.find("\\Release\\dx8\\") != std::string::npos, "MEGA (DLL): dx8 klasörü");
        CHECK(v[8].outDir.find("\\Release\\dx12\\") != std::string::npos, "MEGA (DLL): dx12 klasörü");
        CHECK(v[10].outDir.find("\\Debug\\dx8\\") != std::string::npos, "MEGA (DLL): Debug dx8 bloğu");
        CHECK(v[19].outDir.find("\\Debug\\dx12\\x64\\") != std::string::npos, "MEGA (DLL): Debug dx12 x64");
        CHECK(v[0].backend == 5, "MEGA (DLL): DX8 İLK (kullanıcı listesi: dx8→dx12)");
    }

    // ---- 5) etiketler ----
    {
        BuildJob j; j.sln = SLN; j.projectName = PN; j.config = "Release";
        j.platform = "x64"; j.backend = 0; j.dll = false;
        CHECK(JobLabel(j).find("Dx11") == 0 || JobLabel(j).find("DX11") == 0, "etiket: DX adı ile başlar");
        CHECK(JobLabel(j).find("x64") != std::string::npos &&
              JobLabel(j).find("Release") != std::string::npos, "etiket: bit + tip içerir");
        j.backend = 4; j.platform = "x86"; j.config = "Debug";
        std::string lb = JobLabel(j);
        CHECK(lb.find("OpenGL3") != std::string::npos, "etiket: OpenGL3 tam ad");
        CHECK(lb.find("x86") != std::string::npos && lb.find("Debug") != std::string::npos,
              "etiket: x86 + Debug");
    }

    // ---- 6) çıktı yolu tahmini (MSBuild varsayılan OutDir) ----
    {
        CHECK(PredictOutput("C:\\P\\D", "Denem", "Release", "x64", false)
              == "C:\\P\\D\\x64\\Release\\Denem.exe",
              "çıktı: x64 → <sln>\\x64\\Release\\<Ad>.exe");
        CHECK(PredictOutput("C:\\P\\D", "Denem", "Debug", "x86", true)
              == "C:\\P\\D\\Debug\\Denem.dll",
              "çıktı: x86 → platform klasörü YOK, DLL uzantısı");
        CHECK(PredictOutput("C:\\P\\D\\", "Denem", "Release", "x64", false)
              == "C:\\P\\D\\x64\\Release\\Denem.exe",
              "çıktı: sondaki tersbölüş toleransı");
    }

    // ---- 7) FindOutputOnDisk: diskte gerçeği bulur (Linux yollarıyla) ----
    {
        std::string tmp = "/tmp/imgod_v82_out";
        std::string dir = tmp + "/x64/Release";
        std::string file = dir + "/Denem.exe";
        // temizle + kur
        remove(file.c_str());
        mkdir(tmp.c_str(), 0755);
        mkdir((tmp + "/x64").c_str(), 0755);
        mkdir(dir.c_str(), 0755);
        FILE* f = fopen(file.c_str(), "wb");
        if (f) { fputs("MZ", f); fclose(f); }

        BuildJob j; j.sln = tmp + "/Denem.sln"; j.projectName = "Denem";
        j.config = "Release"; j.platform = "x64"; j.backend = 0; j.dll = false;
        std::string got = FindOutputOnDisk(j);
        CHECK(got.find("Denem.exe") != std::string::npos, "çıktı bulma: exe diskte bulundu");
        remove(file.c_str());
        CHECK(FindOutputOnDisk(j).empty(), "çıktı bulma: dosya yoksa boş döner");
        // alternatif uzantı: .exe yok ama .dll VAR (EXE↔DLL karışıklığı)
        f = fopen((dir + "/Denem.dll").c_str(), "wb");
        if (f) { fclose(f); }
        CHECK(FindOutputOnDisk(j).find("Denem.dll") != std::string::npos,
              "çıktı bulma: alternatif uzantı (.dll) yakalanır");
        remove((dir + "/Denem.dll").c_str());
    }

    // ---- 8) komut satırı ----
    {
        BuildJob j; j.sln = SLN; j.projectName = PN; j.config = "Release";
        j.platform = "x86"; j.backend = 0;
        std::string c = BuildCommandLine("C:\\MSB\\MSBuild.exe", j);
        CHECK(c.find("\"C:\\MSB\\MSBuild.exe\"") == 0, "komut: MSBuild yolu tırnaklı");
        CHECK(c.find("-p:Configuration=Release") != std::string::npos, "komut: Configuration");
        CHECK(c.find("-p:Platform=x86") != std::string::npos, "komut: çözüm platformu x86 (Win32 değil)");
        CHECK(c.find("-nr:false") != std::string::npos, "komut: düğüm yeniden kullanımı kapalı (iptal temiz)");
        CHECK(c.find("-m") != std::string::npos && c.find("-nologo") != std::string::npos,
              "komut: paralel + nologo");
    }

    // ---- 9) özet ayrıştırma (TR + EN MSBuild çıktıları) ----
    {
        std::string tr =
            "  Denem -> C:\\P\\D\\x64\\Release\\Denem.exe\n"
            "    0 Uyar\u0131\n"
            "    2 Hata\n"
            "Ge\u00e7en s\u00fcre 00:00:03.41\n";
        BuildSummary s = ParseSummary(tr);
        CHECK(s.hasSummaryLine && s.errors == 2 && s.warnings == 0,
              "özet (TR): 2 hata / 0 uyarı okundu");
        std::string en =
            "  Denem -> C:\\P\\D\\x64\\Release\\Denem.exe\n"
            "    1 Warning(s)\n"
            "    0 Error(s)\n";
        s = ParseSummary(en);
        CHECK(s.hasSummaryLine && s.errors == 0 && s.warnings == 1,
              "özet (EN): 0 error / 1 warning okundu");
        std::string inlineErr =
            "Main.cpp(42): error C2065: 'x': undeclared identifier\n"
            "Main.cpp(43): error C2143: syntax error\n"
            "Main.cpp(10): warning C4244: conversion\n";
        s = ParseSummary(inlineErr);
        CHECK(!s.hasSummaryLine && s.errors == 2 && s.warnings == 1,
              "özet (satır içi): 2 error Cxxxx + 1 warning sayıldı");
        s = ParseSummary("");
        CHECK(s.errors == 0 && s.warnings == 0, "özet: boş log temiz");
    }

    // ---- 10) durum makinesi temel sözleşmeler (derleme olmadan) ----
    {
        CHECK(!IsRunning(), "durum: başlangıçta boşta");
        CHECK(Progress() == 0.0f, "durum: boş kuyrukta ilerleme 0");
        std::string err;
        std::vector<BuildJob> empty;
        CHECK(!Start(empty, &err) && err.find("bo") != std::string::npos,
              "başlat: boş kuyruk reddedilir");
        Cancel();   // boştayken iptal — çökmemeli
        Clear();
        CHECK(!IsRunning(), "durum: iptal/temizle sonrası boşta");
    }

    printf("\nSONUÇ: %d PASS / %d FAIL\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
