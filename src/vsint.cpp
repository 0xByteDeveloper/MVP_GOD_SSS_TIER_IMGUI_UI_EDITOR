// vsint.cpp — VS entegrasyonu: Windows'ta Toolhelp32 taraması, taşınabilir disk taraması
#include "vsint.h"
#include "imgod.h"
#include <set>

#ifdef _WIN32
#include <windows.h>
#include <tlhelp32.h>
#include <shellapi.h>   // ShellExecuteA/W — VS başlatma (v7)
#else
#include <dirent.h>
#include <sys/stat.h>
#include <string.h>
#endif

namespace vsint {

static bool g_connected = false;
static std::string g_sln, g_projDir;

#ifdef _WIN32
std::vector<VSInstance> Enumerate() {
    std::vector<VSInstance> out;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return out;
    PROCESSENTRY32W pe = { sizeof(pe) };
    if (Process32FirstW(snap, &pe)) {
        do {
            std::wstring exe(pe.szExeFile);
            if (exe == L"devenv.exe") {
                VSInstance v;
                v.pid = pe.th32ProcessID;
                // ana pencereyi bul (EnumWindows — süreç kimliğine göre)
                struct FW { DWORD pid; char title[512]; bool found; } fw{ pe.th32ProcessID, "", false };
                EnumWindows([](HWND h, LPARAM lp) -> BOOL {
                    FW* fw = (FW*)lp;
                    DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
                    if (pid == fw->pid && IsWindowVisible(h) && GetWindowTextLengthW(h) > 0) {
                        wchar_t buf[512]; GetWindowTextW(h, buf, 512);
                        size_t n = 0;
                        while (n < 511 && buf[n]) { fw->title[n] = (char)(buf[n] < 128 ? buf[n] : '?'); n++; }
                        fw->title[n] = 0;
                        fw->found = true;
                        return FALSE;   // ilk görünür pencere yeterli
                    }
                    return TRUE;
                }, (LPARAM)&fw);
                v.title = fw.title;
                // başlıktan çözüm adı ayıkla: "MySolution - Microsoft Visual Studio"
                if (!v.title.empty()) {
                    size_t dash = v.title.find(" - Microsoft Visual Studio");
                    if (dash == std::string::npos) dash = v.title.find(" - Visual Studio");
                    if (dash != std::string::npos) v.solutionName = v.title.substr(0, dash);
                    size_t par = v.title.rfind('(');
                    if (par != std::string::npos && v.title.find("Visual Studio") != std::string::npos) {
                        std::string ver = v.title.substr(par + 1);
                        size_t close = ver.find(')');
                        if (close != std::string::npos) v.version = ver.substr(0, close);
                    }
                }
                if (!v.solutionName.empty()) v.solutionPath = FindSlnOnDisk(v.solutionName);
                out.push_back(v);
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return out;
}
#else
std::vector<VSInstance> Enumerate() {
    // Wine-öncesi Unix/Wine ortamında çalışan devenv yok — boş liste, VS'siz akış tam işler
    return {};
}
#endif

std::vector<std::string> FindSlnsUnder(const std::string& dir, int depth) {
    std::vector<std::string> out;
    if (depth < 0 || dir.empty() || !FileExistsA(dir)) return out;
    // direkt .sln'ler
    std::vector<std::string> files = ListFilesA(dir, ".sln");
    for (auto& f : files) out.push_back(f);
    // alt klasörler (bin/obj/.vs/node_modules atla)
    std::vector<std::string> subs = ListFilesA(dir, "");
    (void)subs;
    // dizin listesi için ayrı tarama:
#ifdef _WIN32
    WIN32_FIND_DATAA fd; HANDLE h;
    std::string pat = dir + "\\*";
    h = FindFirstFileA(pat.c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                std::string n(fd.cFileName);
                if (n == "." || n == ".." || n == "bin" || n == "obj" || n == ".vs" || n == "node_modules") continue;
                auto sub = FindSlnsUnder(dir + "\\" + n, depth - 1);
                for (auto& s : sub) out.push_back(s);
            }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
#else
    DIR* d = opendir(dir.c_str());
    if (d) {
        struct dirent* e;
        while ((e = readdir(d)) != nullptr) {
            std::string n(e->d_name);
            if (n == "." || n == ".." || n == "bin" || n == "obj" || n == ".vs" || n == "node_modules") continue;
            std::string full = JoinPathA(dir, n);
            struct stat st;
            if (stat(full.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) {
                auto sub = FindSlnsUnder(full, depth - 1);
                for (auto& s : sub) out.push_back(s);
            }
        }
        closedir(d);
    }
#endif
    // tekrarları ayıkla
    std::set<std::string> seen;
    std::vector<std::string> uniq;
    for (auto& s : out) if (seen.insert(s).second) uniq.push_back(s);
    return uniq;
}

std::string FindSlnOnDisk(const std::string& solutionName) {
    // bilinen kökler — Windows kullanıcı klasörleri
    const char* roots[] = {
        "C:\\Users\\Public\\Documents", "C:\\source", "C:\\src", "C:\\repos",
        "D:\\source", "D:\\repos",
    };
    for (const char* r : roots) {
        if (!FileExistsA(r)) continue;
        auto slns = FindSlnsUnder(r, 3);
        for (auto& s : slns) {
            std::string base = BaseNameA(s);
            if (base.size() > 4 && base.substr(0, base.size() - 4) == solutionName) return s;
        }
    }
    return "";
}

bool Connect(const std::string& solutionPath, const std::string& projectDir) {
    if (!FileExistsA(solutionPath)) return false;
    g_sln = solutionPath;
    g_projDir = projectDir.empty() ? DirOfA(solutionPath) : projectDir;
    g_connected = true;
    return true;
}
void Disconnect() { g_connected = false; g_sln.clear(); g_projDir.clear(); }
bool IsConnected() { return g_connected; }
std::string ConnectedSln() { return g_sln; }
std::string ProjectDir() { return g_projDir; }

bool OpenSolution(const std::string& slnPath) {
#ifdef _WIN32
    if (!FileExistsA(slnPath)) return false;
    HINSTANCE h = ShellExecuteA(nullptr, "open", slnPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return (INT_PTR)h > 32;
#else
    (void)slnPath;
    return false;   // Wine altında VS yok — zarif başarısızlık
#endif
}

// ============================================================================
//  v7 — KURULU VS KEŞFİ + BAŞLATMA
// ============================================================================
#ifdef _WIN32

// vswhere.exe çıktısını satır satır oku (CreateProcess + boru)
static std::vector<std::string> RunVswhere(const std::wstring& args) {
    std::vector<std::string> lines;
    // vswhere konumu: %ProgramFiles(x86)%\Microsoft Visual Studio\Installer
    wchar_t pf[MAX_PATH] = {};
    const wchar_t* root = nullptr;
    if (GetEnvironmentVariableW(L"ProgramFiles(x86)", pf, MAX_PATH)) root = pf;
    else if (GetEnvironmentVariableW(L"ProgramFiles", pf, MAX_PATH)) root = pf;
    if (!root || !*root) return lines;
    std::wstring vsw = std::wstring(root) + L"\\Microsoft Visual Studio\\Installer\\vswhere.exe";
    if (GetFileAttributesW(vsw.c_str()) == INVALID_FILE_ATTRIBUTES) return lines;

    SECURITY_ATTRIBUTES sa = { sizeof(sa), nullptr, TRUE };
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return lines;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);

    std::wstring cmd = L"\"" + vsw + L"\" " + args;
    STARTUPINFOW si = { sizeof(si) };
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = wr; si.hStdError = wr; si.hStdInput = nullptr;
    PROCESS_INFORMATION pi = {};
    std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back(0);
    if (!CreateProcessW(nullptr, cmdBuf.data(), nullptr, nullptr, TRUE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        CloseHandle(rd); CloseHandle(wr);
        return lines;
    }
    CloseHandle(wr);
    std::string out;
    char buf[4096]; DWORD n = 0;
    while (ReadFile(rd, buf, sizeof buf, &n, nullptr) && n) out.append(buf, n);
    CloseHandle(rd);
    WaitForSingleObject(pi.hProcess, 15000);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);

    // satırlara böl
    size_t start = 0;
    while (start <= out.size()) {
        size_t e = out.find('\n', start);
        std::string line = out.substr(start, e == std::string::npos ? std::string::npos : e - start);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (!line.empty()) lines.push_back(line);
        if (e == std::string::npos) break;
        start = e + 1;
    }
    return lines;
}

static int YearOfVersion(const std::string& ver) {
    // vswhere -property catalog_productLineVersion doğrudan yıl verir (2019).
    // Yedeğe sürüm major'undan çevir: 15→2017, 16→2019, 17→2022
    if (ver.size() >= 4) {
        int y = atoi(ver.c_str());
        if (y >= 2010 && y <= 2099) return y;
    }
    int major = atoi(ver.c_str());
    if (major == 15) return 2017;
    if (major == 16) return 2019;
    if (major == 17) return 2022;
    return 0;
}

static void ProbeCommonDirs(std::vector<VSInstall>& out) {
    // vswhere yoksa (eski yüklemeler): bilinen klasörler
    const wchar_t* roots[] = { L"C:\\Program Files\\Microsoft Visual Studio",
                               L"C:\\Program Files (x86)\\Microsoft Visual Studio" };
    const wchar_t* years[] = { L"2022", L"2019", L"2017" };
    const wchar_t* eds[]   = { L"Community", L"Professional", L"Enterprise", L"BuildTools" };
    for (auto& r : roots) for (auto& y : years) for (auto& e : eds) {
        std::wstring dv = std::wstring(r) + L"\\" + y + L"\\" + e + L"\\Common7\\IDE\\devenv.exe";
        if (GetFileAttributesW(dv.c_str()) != INVALID_FILE_ATTRIBUTES) {
            VSInstall v;
            v.year = _wtoi(y);
            v.installPath = WideStrToUtf8(std::wstring(r) + L"\\" + y + L"\\" + e);
            v.devenv = WideStrToUtf8(dv);
            v.edition = WideStrToUtf8(e);
            bool dup = false;
            for (auto& o : out) if (o.devenv == v.devenv) dup = true;
            if (!dup) out.push_back(v);
        }
    }
}
#endif

std::vector<VSInstall> FindInstalledVS() {
    std::vector<VSInstall> out;
#ifdef _WIN32
    // 1) vswhere — installationPath + yıl satırlarını eşle
    auto paths = RunVswhere(L"-all -products * -property installationPath");
    auto years = RunVswhere(L"-all -products * -property catalog_productLineVersion");
    auto vers  = RunVswhere(L"-all -products * -property catalog_productDisplayVersion");
    for (size_t i = 0; i < paths.size(); i++) {
        VSInstall v;
        v.installPath = paths[i];
        std::string dv = v.installPath;
        for (auto& c : dv) if (c == '/') c = '\\';
        v.devenv = dv + "\\Common7\\IDE\\devenv.exe";
        if (!FileExistsA(v.devenv)) continue;      // devenv yoksa (BuildTools vb.) geç
        v.year = (i < years.size()) ? YearOfVersion(years[i]) : 0;
        if (!v.year) {
            // yoldan çözümle: ...\2019\Community
            size_t p1 = dv.find("\\2017\\"); size_t p2 = dv.find("\\2019\\"); size_t p3 = dv.find("\\2022\\");
            if (p2 != std::string::npos) v.year = 2019;
            else if (p3 != std::string::npos) v.year = 2022;
            else if (p1 != std::string::npos) v.year = 2017;
        }
        // sürüm + edition: "16.11.35..." / yoldan
        if (i < vers.size()) v.version = vers[i];
        size_t sp = v.devenv.find_last_of('\\', v.devenv.find_last_of('\\') - 1);
        if (sp != std::string::npos) v.edition = v.devenv.substr(sp + 1, v.devenv.find_last_of('\\') - sp - 1);
        out.push_back(v);
    }
    // 2) yedek: bilinen klasörler (vswhere kurulmamışsa)
    ProbeCommonDirs(out);
    // sırala: 2022 → 2019 → 2017
    std::sort(out.begin(), out.end(), [](const VSInstall& a, const VSInstall& b) { return a.year > b.year; });
#endif
    return out;
}

std::string FindDevenvByYear(int year) {
    if (year <= 0) return "";
    for (auto& v : FindInstalledVS())
        if (v.year == year) return v.devenv;
    return "";
}

bool LaunchSolutionInVS(const std::string& slnPath, int yearWanted,
                        std::string* vsUsed, std::string* err) {
    if (vsUsed) vsUsed->clear();
    if (err) err->clear();
    if (!FileExistsA(slnPath)) {
        if (err) *err = "cozum dosyasi yok: " + slnPath;
        return false;
    }
#ifdef _WIN32
    std::string devenv = yearWanted > 0 ? FindDevenvByYear(yearWanted) : "";
    if (devenv.empty() && yearWanted != 2019) devenv = FindDevenvByYear(2019);   // yedek: VS2019
    if (!devenv.empty()) {
        std::wstring dv = Utf8ToWideStr(devenv);
        std::wstring args = L"\"" + Utf8ToWideStr(slnPath) + L"\"";
        HINSTANCE h = ShellExecuteW(nullptr, L"open", dv.c_str(), args.c_str(), nullptr, SW_SHOWNORMAL);
        if ((INT_PTR)h > 32) {
            if (vsUsed) *vsUsed = devenv;
            return true;
        }
        if (err) *err = "devenv baslatilamadi: " + devenv;
        return false;
    }
    // devenv bulunamadı → .sln varsayılan ilişkilendirmesi (varsayılan VS açılır)
    if (OpenSolution(slnPath)) {
        if (vsUsed) *vsUsed = "(varsayilan iliskilendirme)";
        return true;
    }
    if (err) *err = "Visual Studio bulunamadi (vswhere + klasor taramasi)";
    return false;
#else
    (void)yearWanted;
    if (err) *err = "Wine/Linux ortaminda VS yok";
    return false;
#endif
}

} // namespace vsint
