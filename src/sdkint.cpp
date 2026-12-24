// ============================================================================
//  sdkint.cpp — ImGui SDK yöneticisi uygulaması
//  Taşınabilir: Windows/Wine/Unix — dosya işlemleri imgod.cpp yardımcılarıyla.
// ============================================================================
#include "sdkint.h"
#include "imgod.h"
#include <cstdlib>
#include <cstring>

#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>     // SHGetFolderPathW (APPDATA yedeği)
#include <shellapi.h>   // ShellExecuteW (klasör aç)
#endif

namespace sdkint {

// ---------------------------------------------------------------------------
//  konum
std::string SdkRoot() {
    const char* appdata = getenv("APPDATA");
    if (!appdata || !*appdata) {
#ifdef _WIN32
        // SHGetFolderPath yedeği (APPDATA nadiren tanımsız olabilir)
        wchar_t buf[MAX_PATH];
        if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, buf)))
            return JoinPathA(WideStrToUtf8(buf), "imgui_sdk");
#endif
        return "";
    }
    std::string root(appdata);
    // sondaki bölü çizgilerini bırakma
    while (!root.empty() && (root.back() == '\\' || root.back() == '/')) root.pop_back();
    if (root.empty()) return "";
    return JoinPathA(root, "imgui_sdk");
}

static std::string Sub(const char* name) {
    std::string r = SdkRoot();
    return r.empty() ? std::string() : JoinPathA(r, name);
}

// ---------------------------------------------------------------------------
//  yerleşim
bool EnsureLayout() {
    std::string root = SdkRoot();
    if (root.empty()) return false;
    if (!MkDirsA(root)) return false;
    if (!MkDirsA(JoinPathA(root, "include/backends"))) return false;
    if (!MkDirsA(JoinPathA(root, "src/backends"))) return false;
    if (!MkDirsA(JoinPathA(root, "lib"))) return false;
    if (!MkDirsA(JoinPathA(root, "editor"))) return false;
    WriteLibBuildBat();          // lib klasörü hazır — betik de dursun
    return true;
}

// ---------------------------------------------------------------------------
//  kurulum sorgusu
static bool ExistsAt(const std::string& sub) {
    std::string p = Sub(sub.c_str());
    return !p.empty() && FileExistsA(p);
}
bool IsInstalled() {
    return ExistsAt("include/imgui.h") && ExistsAt("include/imconfig.h") &&
           ExistsAt("src/imgui.cpp") && ExistsAt("src/imgui_draw.cpp") &&
           ExistsAt("src/backends/imgui_impl_win32.cpp") &&
           ExistsAt("include/backends/imgui_impl_win32.h");
}

std::string Version() {
    std::string txt;
    if (!ReadFileTextA(Sub("include/imgui.h"), txt)) return "";
    // #define IMGUI_VERSION       "1.91.8"
    size_t p = txt.find("#define IMGUI_VERSION ");
    if (p == std::string::npos) return "";
    size_t q = txt.find('"', p);
    if (q == std::string::npos) return "";
    size_t e = txt.find('"', q + 1);
    if (e == std::string::npos) return "";
    return txt.substr(q + 1, e - q - 1);
}

// ---------------------------------------------------------------------------
//  editör yanındaki SDK kaynağını bul (CopyImGuiSdk ile aynı kök arama)
static std::string FindEditorSdkDir() {
    std::vector<std::string> roots{ g_exeDirA };
    for (int up = 0; up < 4; up++) {
        size_t slash = roots.back().find_last_of("/\\");
        if (slash == std::string::npos) break;
        roots.push_back(roots.back().substr(0, slash));
    }
    roots.push_back(".");
    for (auto& r : roots) {
        std::string cand = JoinPathA(r, "imgui");
        if (FileExistsA(JoinPathA(cand, "imgui.h"))) return cand;
    }
    return "";
}

int InstallFromEditor(std::string* err) {
    std::string root = SdkRoot();
    if (root.empty()) { if (err) *err = "APPDATA bulunamadi"; return -1; }
    std::string src = FindEditorSdkDir();
    if (src.empty()) { if (err) *err = "editor yaninda imgui/ SDK klasoru yok"; return -1; }
    if (!EnsureLayout()) { if (err) *err = "klasor olusturulamadi: " + root; return -1; }

    int written = 0;
    auto CopyIf = [&](const std::string& from, const std::string& to) -> bool {
        std::string data;
        if (!ReadFileTextA(from, data)) return true;      // kaynak yok — sessiz geç
        if (FileExistsA(to)) {                            // mevcut — üzerine yazma
            std::string cur;
            if (ReadFileTextA(to, cur) && cur.size() == data.size()) return true;
        }
        if (!WriteFileTextA(to, data)) { if (err) *err = "yazilamadi: " + to; return false; }
        written++;
        return true;
    };

    // ---- çekirdek: başlıklar → include, kaynaklar → src ----
    const char* coreH[] = { "imgui.h", "imconfig.h", "imgui_internal.h",
                            "imstb_rectpack.h", "imstb_textedit.h", "imstb_truetype.h",
                            "LICENSE.txt" };
    const char* coreCpp[] = { "imgui.cpp", "imgui_draw.cpp", "imgui_tables.cpp",
                              "imgui_widgets.cpp", "imgui_demo.cpp" };
    for (auto& h : coreH)
        if (!CopyIf(JoinPathA(src, h), JoinPathA(Sub("include"), h))) return -1;
    for (auto& c : coreCpp)
        if (!CopyIf(JoinPathA(src, c), JoinPathA(Sub("src"), c))) return -1;

    // ---- backend'ler: düzen iki çeşit olabilir ----
    //   a) resmi SDK: <src>\backends\imgui_impl_*.cpp/.h
    //   b) editör paketi (düz): <src>\imgui_impl_*.cpp/.h
    std::string srcBack = JoinPathA(src, "backends");
    bool flat = !FileExistsA(JoinPathA(srcBack, "imgui_impl_win32.cpp"));
    std::vector<std::string> names = ListFilesA(flat ? src : srcBack, ".cpp");
    // .mm (metal/osx) ve .h'leri de tara — başlıklar include\backends'e
    for (auto& ext : { std::string(".h"), std::string(".mm") }) {
        for (auto& f : ListFilesA(flat ? src : srcBack, ext)) names.push_back(f);
    }
    // yardımcı alt klasörler (vulkan\, sdlgpu3\ gölge dosyaları)
    static const char* auxDirs[] = { "vulkan", "sdlgpu3" };
    for (auto& ad : auxDirs) {
        std::string sdir = JoinPathA(flat ? src : srcBack, ad);
        if (FileExistsA(sdir)) {
            MkDirsA(JoinPathA(Sub("src/backends"), ad));
            for (auto& f : ListFilesA(sdir, "")) {
                std::string base = BaseNameA(f);
                CopyIf(f, JoinPathA(JoinPathA(Sub("src/backends"), ad), base));
            }
        }
    }
    for (auto& f : names) {
        std::string base = BaseNameA(f);
        std::string ext = base.size() > 4 ? base.substr(base.size() - 4) : "";
        if (base.rfind("imgui_impl_", 0) != 0) continue;
        if (ext == ".cpp" || ext == ".mm") {
            // kaynak → src\backends (win32/dx9..12/opengl3 + diğer tüm platformlar)
            if (!CopyIf(f, JoinPathA(Sub("src/backends"), base))) return -1;
        } else {
            // başlık (+ loader) → include\backends
            if (!CopyIf(f, JoinPathA(Sub("include/backends"), base))) return -1;
        }
    }
    // opengl3 loader başlığı özel: kaynakla aynı klasörde de dursun
    // (SDK'sız derleyenler için ekstra güvence — quoted include öncelikle kendi
    //  klasörüne bakar; loader include\backends'te zaten çözülür)
    return written;
}

// ---------------------------------------------------------------------------
//  lib\build_imgui_lib.bat — VS2019 geliştirici ortamıyla imgui.lib üretimi
bool WriteLibBuildBat() {
    std::string bat = Sub("lib/build_imgui_lib.bat");
    if (bat.empty()) return false;
    std::string out =
        "@echo off\r\n"
        "rem ============================================================\r\n"
        "rem  imgui_sdk\\lib\\build_imgui_lib.bat\r\n"
        "rem  Dear ImGui cekirdegini TEK imgui.lib statik kutuphanesine derler.\r\n"
        "rem  Kullanim: VS2019 'Developer Command Prompt' icinde calistirin.\r\n"
        "rem  NOT: ZORUNLU DEGIL - uretilen projeler SDK kaynaklarini dogrudan\r\n"
        "rem       derledigi icin bos lib klasoruyle de derlenir. Bu betik sadece\r\n"
        "rem       kutupphane modunu tercih edenler icindir.\r\n"
        "rem ============================================================\r\n"
        "setlocal\r\n"
        "set SDKROOT=%~dp0..\r\n"
        "if not exist \"%SDKROOT%\\src\\imgui.cpp\" ( echo [HATA] %SDKROOT%\\src\\imgui.cpp yok & exit /b 1 )\r\n"
        "where cl >nul 2>&1 || ( echo [HATA] cl.exe bulunamadi - Developer Command Prompt kullanin & exit /b 1 )\r\n"
        "echo [1/3] Cekirdek derleniyor (x64)...\r\n"
        "cd /d \"%SDKROOT%\\src\"\r\n"
        "cl /c /nologo /O2 /EHsc /MD /std:c++17 /I. /I..\\include imgui.cpp imgui_draw.cpp imgui_tables.cpp imgui_widgets.cpp || exit /b 1\r\n"
        "echo [2/3] imgui.lib olusturuluyor...\r\n"
        "lib /nologo /OUT:..\\lib\\imgui.lib imgui.obj imgui_draw.obj imgui_tables.obj imgui_widgets.obj || exit /b 1\r\n"
        "del /q imgui.obj imgui_draw.obj imgui_tables.obj imgui_widgets.obj >nul 2>&1\r\n"
        "echo [3/3] Tamamlandi: %SDKROOT%\\lib\\imgui.lib\r\n"
        "endlocal\r\n";
    return WriteFileTextA(bat, out);
}

// ---------------------------------------------------------------------------
bool OpenSdkFolder() {
    std::string root = SdkRoot();
    if (root.empty()) return false;
    MkDirsA(root);
#ifdef _WIN32
    std::wstring w = Utf8ToWideStr(root);
    HINSTANCE h = ShellExecuteW(nullptr, L"open", L"explorer.exe", w.c_str(), nullptr, SW_SHOWNORMAL);
    return (INT_PTR)h > 32;
#else
    return system((std::string("xdg-open \"") + root + "\" >/dev/null 2>&1").c_str()) == 0;
#endif
}

std::string StatusText() {
    if (SdkRoot().empty()) return "SDK yeri belirlenemedi (APPDATA yok)";
    if (!IsInstalled()) return "eksik — kurulum gerekli";
    std::string v = Version();
    int be = (int)ListFilesA(Sub("src/backends"), ".cpp").size();
    return "kurulu (v" + (v.empty() ? "?" : v) + ", " + std::to_string(be) + " backend)";
}

} // namespace sdkint
