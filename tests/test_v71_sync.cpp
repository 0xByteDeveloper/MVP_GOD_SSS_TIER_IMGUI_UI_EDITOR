// ============================================================================
//  test_v71_sync.cpp — v7.1 SENKRON + ÇİFT TIK mantık testleri (taşınabilir)
//  Kullanıcı senaryosu: "button ve combobox ekledim, VS projesinde yoktu;
//  çift tıklayınca button1_Click'e götürmüyordu."
//  Test edilenler:
//    A) ExtractPrevCode  — eski .cpp'den işleyici gövdelerini ayıklama
//    B) FindHandlerLine  — <Form>.cpp'de işleyici satırını bulma
//    C) GÖVDE KORUMA     — senkron, kullanıcı kodunu ASLA ezmez
//    D) OTOMATİK SENKRON — model değişince AutoSyncTick projeyi yazar
//    E) YETİM GÖVDE      — nesne silinse de gövde + prototip kalır (derlenir)
//    F) main.cpp İMZASI  — form listesi değişmedikçe kullanıcı main.cpp'i korunur
//    G) UÇTAN UCA        — yeni proje → button+combobox → senkron → VS projesinde VAR
//  Çalıştır: g++ -std=c++17 -Isrc -o /tmp/test_v71 tests/test_v71_sync.cpp \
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
#include <sstream>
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
// dosya değişim anı (write-if-different denetimi için)
static long long MtimeOf(const std::string& p) {
    struct stat st;
    if (stat(p.c_str(), &st) != 0) return -1;
    return (long long)st.st_mtim.tv_sec * 1000000000LL + st.st_mtim.tv_nsec;
}

// sahte editör SDK paketi (test_v7_logic ile aynı yöntem)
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
    WriteFileTextA(JoinPathA(dir, "backends/imgui_impl_opengl3.cpp"), "// gl3\n");
    WriteFileTextA(JoinPathA(dir, "backends/imgui_impl_opengl3_loader.h"), "#pragma once\n");
}

int main() {
    printf("=== v7.1 SENKRON MANTIK TESTLERI ===\n");

    // ---- ortam: APPDATA → sahte kök ----
    std::string tmp = "/tmp/v71test";
    system(("rm -rf " + tmp).c_str());
    MkDirsA(tmp);
    std::string fakeAppdata = JoinPathA(tmp, "Roaming");
    MkDirsA(fakeAppdata);
    setenv("APPDATA", fakeAppdata.c_str(), 1);

    g_catalog.LoadBuiltin();
    forms::Init();

    // ---- A) ExtractPrevCode ----
    printf("-- A) ExtractPrevCode --\n");
    {
        std::string sample =
            "// Form1.cpp\n"
            "#include \"Form1.h\"\n"
            "//== IMGOD:INIT-BEGIN\n"
            "void Form1::Render() {\n"
            "    ImGui::Button(u8\"Selam\");\n"
            "}\n"
            "//== IMGOD:INIT-END\n"
            "//== IMGOD:HANDLERS-BEGIN\n"
            "void Form1::button1_Click() {\n"
            "    int kopek = 42;   // KULLANICI KODU\n"
            "}\n"
            "\n"
            "void Form1::comboBox1_SelectionChanged() {\n"
            "    // secim degisti\n"
            "}\n"
            "\n"
            "//== IMGOD:HANDLERS-END\n"
            "Form1::Form1() {\n"
            "}\n"
            "Form1::~Form1() {}\n"
            "void Form1::OnLoad() {\n"
            "    // benim onload kodum\n"
            "}\n";
        codegen::PrevCode prev;
        codegen::ExtractPrevCode(sample, prev);
        CHECK(prev.loaded, "ExtractPrevCode: loaded bayragi");
        CHECK(prev.handlerBodies.size() == 2, "2 isleyici govdesi ayiklandi (Render haric)");
        CHECK(Contains(prev.handlerBodies["button1_Click"], "KULLANICI KODU"),
              "button1_Click govdesi: kullanici kodu iceride");
        CHECK(Contains(prev.handlerBodies["comboBox1_SelectionChanged"], "secim degisti"),
              "comboBox1_SelectionChanged govdesi ayiklandi");
        CHECK(prev.handlerBodies.count("Render") == 0, "Render editor blogu — AYIKLANMAZ");
        CHECK(Contains(prev.onLoadBody, "benim onload kodum"), "OnLoad govdesi ayiklandi");
        // CRLF dayanımı
        std::string crlf;
        for (char c : sample) { crlf += c; if (c == '\n') crlf += '\r', crlf.pop_back(), crlf += "\r\n"; }
        codegen::PrevCode prev2;
        codegen::ExtractPrevCode(crlf, prev2);
        CHECK(prev2.handlerBodies.count("button1_Click") &&
              Contains(prev2.handlerBodies["button1_Click"], "KULLANICI KODU"),
              "CRLF dosyada da ayiklama calisir (VS kaydetme sonrasi)");
        // FindHandlerLine
        int ln = codegen::FindHandlerLine(sample, "Form1", "button1_Click");
        CHECK(ln == 9, "FindHandlerLine: button1_Click satir 9 (buldu)");
        CHECK(codegen::FindHandlerLine(sample, "Form1", "yokBoyle") == 0, "bulunamayan isleyici = 0");
    }

    // ---- SDK kur (proje üretimi için) ----
    {
        std::string sdkRoot = sdkint::SdkRoot();
        sdkint::EnsureLayout();
        MakeFakeEditorSdk(JoinPathA(tmp, "editorPkg/imgui"));
        g_exeDirA = JoinPathA(tmp, "editorPkg");
        std::string err;
        sdkint::InstallFromEditor(&err);
        CHECK(sdkint::IsInstalled(), "SDK kurulu (test ortami)");
    }

    // ---- G) uçtan uca: yeni proje → button + combobox → senkron ----
    printf("-- G) uc tan uca: kullanici senaryosu --\n");
    std::string projFolder = JoinPathA(tmp, "Projeler");
    MkDirsA(projFolder);
    {
        // forma button + combo koy (kullanicinin yaptigi gibi — katalog adlari:
        // Button / Combo / SliderFloat). Form1 zaten aktif: dogrudan g_model'e.
        Ctrl* b = g_model.Add("Button", 20, 30);
        if (b) { b->name = "button1"; b->Set("Text", "Button1"); b->w = 120; b->h = 28; }
        Ctrl* cb = g_model.Add("Combo", 20, 70);
        if (cb) { cb->name = "comboBox1"; cb->w = 160; cb->h = 26; }
        forms::ParkActiveToModel();   // g_model → Form1 girdisi (üretim güncel veriyle)

        projmgr::CreateParams p;
        p.name = "SyncDeneme";
        p.folder = projFolder;
        p.vsYear = 2019;
        p.openAfter = false;
        std::string err;
        CHECK(projmgr::CreateProject(p, &err), ("CreateProject ok" + (err.empty()?"":" err="+err)).c_str());
        std::string pd = JoinPathA(projFolder, "SyncDeneme");
        std::string cpp = Slurp(JoinPathA(pd, "Form1.cpp"));
        CHECK(Contains(cpp, "button1"), "uretim: button1 Form1.cpp icinde");
        CHECK(Contains(cpp, "comboBox1"), "uretim: comboBox1 Form1.cpp icinde");
        CHECK(Contains(cpp, "void Form1::button1_Click()"), "button1_Click stub uretildi");
        CHECK(Contains(cpp, "void Form1::comboBox1_SelectionChanged()"),
              "comboBox1_SelectionChanged stub uretildi");
    }

    // ---- aktif proje kavramı ----
    printf("-- aktif proje --\n");
    CHECK(projmgr::ActiveProject() != nullptr, "CreateProject sonrasi proje AKTIF");
    CHECK(projmgr::ActiveProject()->name == "SyncDeneme", "aktif proje adi dogru");
    CHECK(projmgr::ActiveDir() == JoinPathA(projFolder, "SyncDeneme"), "aktif proje klasoru");

    // ---- C) gövde koruma: kullanıcı kodu yaz → senkron → kod DURUYOR ----
    printf("-- C) govde koruma --\n");
    std::string pd = JoinPathA(projFolder, "SyncDeneme");
    std::string formCppPath = JoinPathA(pd, "Form1.cpp");
    {
        // 1) kullanıcı button1_Click'e kod yazar (VS'de)
        std::string cpp = Slurp(formCppPath);
        size_t p = cpp.find("void Form1::button1_Click() {");
        CHECK(p != std::string::npos, "stub bulundu (kod enjeksiyonu oncesi)");
        size_t e = cpp.find("}", p);
        cpp.insert(e, "\n    MessageBoxA(0, \"TIKLANDI!\", \"button1\", 0);   // KULLANICI_KODU_ISARETI\n");
        // OnLoad'a da kod yaz
        p = cpp.find("void Form1::OnLoad() {");
        e = cpp.find("}", p);
        cpp.insert(e, "\n    // ONLOAD_KODU_ISARETI\n");
        WriteFileTextA(formCppPath, cpp);

        // 2) editörde tasarım değişir: yeni slider + button metni değişir
        Ctrl* sl = g_model.Add("SliderFloat", 20, 110);
        if (sl) { sl->name = "slider1"; sl->w = 180; sl->h = 20; }
        Ctrl* bb = g_model.FindByName("button1");
        if (bb) bb->Set("Text", "YeniMetin");

        // 3) senkron
        std::string st, err;
        CHECK(projmgr::SyncActiveProject(&st, &err), ("SyncActiveProject ok" + (err.empty()?"":" err="+err)).c_str());

        // 4) doğrulama
        std::string cpp2 = Slurp(formCppPath);
        CHECK(Contains(cpp2, "KULLANICI_KODU_ISARETI"),
              "SENKRON SONRASI kullanici govdesi KORUNDU (kod kaybi yok)");
        CHECK(Contains(cpp2, "ONLOAD_KODU_ISARETI"), "OnLoad kullanic kodu korundu");
        CHECK(Contains(cpp2, "slider1"), "yeni slider render koduna AKTI");
        CHECK(Contains(cpp2, "YeniMetin"), "button metin degisikligi akti");
        // stub YOK artık o satırda — gövde kullanıcı gövdesiyle değişti ama imza aynı
        int ln = codegen::FindHandlerLine(cpp2, "Form1", "button1_Click");
        CHECK(ln > 0, "senkron sonrasi button1_Click satiri bulunur (cift tik hedefi)");
        std::string h = Slurp(JoinPathA(pd, "Form1.h"));
        CHECK(Contains(h, "void button1_Click();"), "Form1.h prototipleri guncel");
        CHECK(Contains(h, "void slider1_"), "yeni slider prototipi Form1.h'de");
    }

    // ---- D) otomatik senkron motoru ----
    printf("-- D) otomatik senkron --\n");
    {
        // tasarımı değiştir (dirty) — tick'le: 0.2s'de başlar, 0.5s'de hâlâ beklemede,
        // 2.0s'de yazmış olmalı
        Ctrl* lb = g_model.Add("Checkbox", 20, 150);
        if (lb) lb->name = "checkOto";
        CHECK(lb != nullptr, "Checkbox eklendi (otomatik senkron deneyi)");
        // dirty=TRUE tutulur (kullanıcı Ctrl+S basmadan tasarım değişir —
        // "derledim yoktu" senaryosunun ta kendisi)
        projmgr::AutoSyncTick(0.2, true);
        std::string mid = Slurp(formCppPath);
        CHECK(!Contains(mid, "checkOto"), "bekleme suresi dolmadi → henuz YAZILMADI");
        projmgr::AutoSyncTick(0.5, true);   // 0.3 sn geçti — hâlâ beklemede
        std::string mid2 = Slurp(formCppPath);
        CHECK(!Contains(mid2, "checkOto"), "0.5 sn: henuz YAZILMADI (delay 1.0)");
        projmgr::AutoSyncTick(2.0, true);   // 1.8 sn — DIRTY TRUE İKEN YAZ!
        std::string after = Slurp(formCppPath);
        CHECK(Contains(after, "checkOto"), "AutoSyncTick: degisimden ~1sn sonra OTOMATIK yazildi (kaydetmeden!)");
        CHECK(Contains(after, "KULLANICI_KODU_ISARETI"), "otomatik senkron da govdeyi ezmedi");
        CHECK(!projmgr::SyncStatusText().empty(), "SyncStatusText dolu (durum cubugu)");
    }

    // ---- E) yetim gövde: nesneyi sil → gövde + prototip kalır ----
    printf("-- E) yetim govde --\n");
    {
        Ctrl* cb = g_model.FindByName("comboBox1");
        CHECK(cb != nullptr, "comboBox1 modelde var (silme oncesi)");
        std::vector<Ctrl*> del{ cb };
        g_model.DeleteList(del);
        CHECK(g_model.FindByName("comboBox1") == nullptr, "comboBox1 tasarimdan silindi");
        std::string st, err;
        CHECK(projmgr::SyncActiveProject(&st, &err), "silme sonrasi senkron ok");
        std::string cpp3 = Slurp(formCppPath);
        std::string h3 = Slurp(JoinPathA(pd, "Form1.h"));
        CHECK(Contains(cpp3, "comboBox1_SelectionChanged") && Contains(cpp3, "secim degisti") == false,
              "comboBox1 govdesi DOSYADA KALDI (kod korundu)");
        CHECK(!Contains(cpp3, "comboBox1.Draw()"), "comboBox1 RENDER kodu kalkti (tasarim dogru)");
        CHECK(Contains(h3, "void comboBox1_SelectionChanged();"),
              "Form1.h'de prototip de korundu → proje DERLENIR");
    }

    // ---- F) main.cpp imza koruması ----
    printf("-- F) main.cpp imza --\n");
    {
        std::string mainPath = JoinPathA(pd, "main.cpp");
        std::string mc = Slurp(mainPath);
        CHECK(Contains(mc, "//== IMGOD:MAIN-SIG "), "main.cpp imza satiri tasiyor");
        // kullanıcı main.cpp'e kendi satırını ekler
        mc += "\n// KULLANICI_MAIN_ISARETI\n";
        WriteFileTextA(mainPath, mc);
        long long t1 = MtimeOf(mainPath);
        // senkron (form listesi aynı → main.cpp DOKUNULMAMALI)
        struct timespec ts = { 0, 200 * 1000 * 1000 };   // 0.2s bekle — mtime kesin ayrışsın
        nanosleep(&ts, nullptr);
        std::string st, err;
        CHECK(projmgr::SyncActiveProject(&st, &err), "imza aynisi senkronu");
        CHECK(MtimeOf(mainPath) == t1, "main.cpp DOKUNULMADI (imza ayni → zaman damgasi korundu)");
        CHECK(Contains(Slurp(mainPath), "KULLANICI_MAIN_ISARETI"), "kullanici main.cpp kodu duruyor");
        // yeni form eklenince → imza değişir → main.cpp yenilenir (form kayitlari lazim)
        forms::NewForm("Form2");
        CHECK(projmgr::SyncActiveProject(&st, &err), "yeni form sonrasi senkron");
        std::string mc2 = Slurp(mainPath);
        CHECK(Contains(mc2, "Form2.h"), "form listesi degisti → main.cpp yenilendi (Form2 kayitli)");
    }

    // ---- B ek) FindHandlerLine: üretilmiş dosyada çift tık hedefi ----
    printf("-- B) FindHandlerLine (uretilmis dosya) --\n");
    {
        std::string cpp = Slurp(formCppPath);
        int ln = codegen::FindHandlerLine(cpp, "Form1", "button1_Click");
        CHECK(ln > 0, "button1_Click satiri bulunur");
        // satır gerçekten imzayı içeriyor mu (1 tabanlı doğrulama)
        std::istringstream in(cpp);
        std::string line;
        int n = 0;
        while (std::getline(in, line) && n < ln - 1) n++;
        CHECK(Contains(line, "void Form1::button1_Click()"), "satir numarasi dogru (1 tabanli)");
    }

    printf("\n=== SONUC: %d PASS / %d FAIL ===\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
