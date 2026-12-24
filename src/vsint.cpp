// vsint.cpp — VS entegrasyonu: Windows'ta Toolhelp32 taraması, taşınabilir disk taraması
#include "vsint.h"
#include "imgod.h"
#include <set>
#include <cstdlib>      // v7.2: getenv — USERPROFILE kökleri

#ifdef _WIN32
#include <windows.h>
#include <tlhelp32.h>
#include <shellapi.h>   // ShellExecuteA/W — VS başlatma (v7)
#include <objbase.h>    // v7.1: ROT + DTE late-binding
#include <oleauto.h>    // v7.1: Variant/SysAllocString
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
    // v7.2: %USERPROFILE%\Documents / Desktop / Downloads EKLENDİ (kullanıcının
    // projeleri orada üretiliyor — eskiden yalnız Public\Documents/source/repos
    // taranıyordu ve "çözüm yolu bulunamadı" dosya diyaloğuna düşüyordu)
    std::vector<std::string> roots;
    if (const char* up = getenv("USERPROFILE")) {
        roots.push_back(JoinPathA(up, "Documents"));
        roots.push_back(JoinPathA(up, "Desktop"));
        roots.push_back(JoinPathA(up, "Downloads"));
    }
    const char* fixedRoots[] = {
        "C:\\Users\\Public\\Documents", "C:\\source", "C:\\src", "C:\\repos",
        "D:\\source", "D:\\repos",
    };
    for (const char* r : fixedRoots) roots.push_back(r);
    for (auto& r : roots) {
        if (!FileExistsA(r)) continue;
        auto slns = FindSlnsUnder(r, 3);
        for (auto& s : slns) {
            std::string base = BaseNameA(s);
            if (base.size() > 4 && base.substr(0, base.size() - 4) == solutionName) return s;
        }
    }
    return "";
}

// v7.2 — .sln içinden proje (.vcxproj) listesi çıkar (Faz 2.30
// EnumerateProjectsOfSolution): "Project(\"{GUID}\") = \"Ad\", \"yol.vcxproj\", \"{GUID}\""
// satırları ayrıştırılır; göreli yollar sln klasöründen çözülür; diskte olmayanlar atılır.
std::vector<std::string> ProjectsOfSolution(const std::string& slnPath) {
    std::vector<std::string> out;
    std::string txt;
    if (!ReadFileTextA(slnPath, txt)) return out;
    std::string dir = DirOfA(slnPath);
    size_t p = 0;
    while ((p = txt.find("Project(\"", p)) != std::string::npos) {
        size_t e = txt.find('\n', p);
        if (e == std::string::npos) e = txt.size();
        std::string line = txt.substr(p, e - p);
        p = e + 1;
        // biçim: Project("{guid}") = "Ad", "Rel\Path.vcxproj", "{guid}"
        size_t cq = line.find("\", \"");          // Ad ile yol arasındaki ayraç
        if (cq == std::string::npos) continue;
        size_t pathBeg = cq + 4;
        size_t pathEnd = line.find("\"", pathBeg);
        if (pathEnd == std::string::npos) continue;
        std::string rel = line.substr(pathBeg, pathEnd - pathBeg);
        if (rel.size() < 8 || rel.rfind(".vcxproj") != rel.size() - 8) continue;
        // göreli yolu sln klasörüne göre çöz — Windows ayracını taşınabilir yapa
        // (\\ → / : hem Windows fopen/stat hem Linux testleri kabul eder)
        for (auto& c : rel) if (c == '\\') c = '/';
        std::string full = rel.size() > 2 && rel[1] == ':' ? rel : JoinPathA(dir, rel);
        if (FileExistsA(full)) out.push_back(full);
    }
    return out;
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

// v7.7 — başlıktaki çözüm adı aranan .sln ile aynı mı?
// ("DenemImgui" == "DenemImgui"; "DenemImgui (Running)" de eşleşir — VS
// hata ayıklama sırasında başlığa "(Running)" eki düşer; büyük/küçük harf
// duyarsız; yalnız önek+parantez-eki kabul edilir → "DenemImgui2" EŞLEŞMEZ)
bool SlnTitleEq(const std::string& a, const std::string& b) {   // v7.7 (test edilebilir — vsint.h)
    auto lo = [](std::string s) {
        for (auto& c : s) c = (char)tolower((unsigned char)c);
        return s;
    };
    std::string la = lo(a), lb = lo(b);
    if (la == lb) return true;
    const std::string& lng = la.size() > lb.size() ? la : lb;
    const std::string& sht = la.size() > lb.size() ? lb : la;
    return lng.size() > sht.size() + 2 && lng.compare(0, sht.size(), sht) == 0 &&
           lng[sht.size()] == ' ' && lng[sht.size() + 1] == '(' && lng.back() == ')';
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
    // v7.7 KULLANICI İSTEĞİ: "son projeyi aç — proje ZATEN açıksa tekrar sln
    // açmasa". Çalışan devenv'lerin pencere başlıklarında çözüm adı ara;
    // bulursan YENİ örnek başlatma — o pencereyi öne getir.
    {
        std::string base = BaseNameA(slnPath);              // "DenemImgui.sln"
        size_t dot = base.rfind('.');
        if (dot != std::string::npos && dot > 0) base = base.substr(0, dot);
        for (auto& v : Enumerate()) {
            if (!SlnTitleEq(v.solutionName, base)) continue;
            // çözüm AÇIK → devenv penceresini öne getir (pid → HWND)
            struct FG { DWORD pid; HWND hwnd; } fg{ v.pid, nullptr };
            EnumWindows([](HWND h, LPARAM lp) -> BOOL {
                FG* fg = (FG*)lp;
                DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
                if (pid == fg->pid && IsWindowVisible(h)) { fg->hwnd = h; return FALSE; }
                return TRUE;
            }, (LPARAM)&fg);
            if (fg.hwnd) {
                if (IsIconic(fg.hwnd)) ShowWindow(fg.hwnd, SW_RESTORE);
                SetForegroundWindow(fg.hwnd);
            }
            if (vsUsed) *vsUsed = "zaten acik — oncelik verildi (yeni ornek ACILMADI)";
            return true;
        }
    }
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

// ============================================================================
//  v7.1 — DTE LATE-BINDING + ÇİFT TIK "SATIRA GİT" AKIŞI
//  (özgün M2GodWin32 Faz 2.30 vsint.cpp'den uyarlanmıştır)
// ============================================================================
#ifdef _WIN32

// IDispatch geç bağlama sarmalayıcı (DTE otomasyonu)
struct Disp {
    IDispatch* d = nullptr;
    Disp() {}
    explicit Disp(IDispatch* p) : d(p) {}     // referans DEVRALINMAZ (call owner)
    operator bool() const { return d != nullptr; }

    DISPID IdOf(const wchar_t* name) {
        if (!d) return DISPID_UNKNOWN;
        DISPID id = DISPID_UNKNOWN;
        LPOLESTR n = (LPOLESTR)name;
        if (FAILED(d->GetIDsOfNames(IID_NULL, &n, 1, LOCALE_USER_DEFAULT, &id))) return DISPID_UNKNOWN;
        return id;
    }
    HRESULT Invoke(DISPID id, WORD kind, VARIANT* args, int argc, VARIANT* ret) {
        if (!d) return E_FAIL;
        DISPPARAMS dp = { args, nullptr, (UINT)(argc > 0 ? argc : 0), 0 };
        // Invoke argümanları TERS sırayla ister
        std::vector<VARIANT> rev;
        if (argc > 1) {
            rev.assign(args, args + argc);
            std::reverse(rev.begin(), rev.end());
            dp.rgvarg = rev.data();
        }
        EXCEPINFO ex = { 0 };
        UINT err = 0;
        HRESULT hr = d->Invoke(id, IID_NULL, LOCALE_USER_DEFAULT, kind, &dp, ret, &ex, &err);
        if (ex.bstrDescription) SysFreeString(ex.bstrDescription);
        if (ex.bstrSource) SysFreeString(ex.bstrSource);
        if (ex.bstrHelpFile) SysFreeString(ex.bstrHelpFile);
        return hr;
    }
    VARIANT Get(const wchar_t* name) {
        VARIANT v; VariantInit(&v);
        DISPID id = IdOf(name);
        if (id != DISPID_UNKNOWN) Invoke(id, DISPATCH_PROPERTYGET, nullptr, 0, &v);
        return v;
    }
    VARIANT Call(const wchar_t* name, VARIANT* args = nullptr, int argc = 0) {
        VARIANT v; VariantInit(&v);
        DISPID id = IdOf(name);
        if (id != DISPID_UNKNOWN) Invoke(id, DISPATCH_METHOD | DISPATCH_PROPERTYGET, args, argc, &v);
        return v;
    }
    static VARIANT BStr(const wchar_t* s) {
        VARIANT v; VariantInit(&v);
        v.vt = VT_BSTR;
        v.bstrVal = SysAllocString(s);
        return v;
    }
    static std::wstring Str(const VARIANT& v) {
        if (v.vt == VT_BSTR && v.bstrVal) return v.bstrVal;
        return L"";
    }
};

// yol karşılaştırma: büyük/küçük harf + eğik çizgi yönü duyarsız
static bool SamePathCI(const std::string& a, const std::string& b) {
    if (a.empty() || b.empty()) return false;
    std::string x, y;
    for (char c : a) x += (c == '/') ? '\\' : (char)tolower((unsigned char)c);
    for (char c : b) y += (c == '/') ? '\\' : (char)tolower((unsigned char)c);
    return x == y;
}

// ROT'taki VisualStudio.DTE.* örnekleri
struct DteInfo {
    IDispatch*   dte = nullptr;      // Release çağıranın sorumluluğunda
    unsigned long pid = 0;
    HWND         hwnd = nullptr;
    std::string  solutionPath;       // utf-8 (boş = çözüm açılmamış)
};

static void CollectDteFromROT(std::vector<DteInfo>& out) {
    IRunningObjectTable* rot = nullptr;
    IEnumMoniker* em = nullptr;
    IBindCtx* bc = nullptr;
    if (FAILED(CreateBindCtx(0, &bc))) return;
    if (FAILED(GetRunningObjectTable(0, &rot))) { bc->Release(); return; }
    rot->EnumRunning(&em);
    IMoniker* mk = nullptr;
    while (em && em->Next(1, &mk, nullptr) == S_OK) {
        LPOLESTR disp = nullptr;
        if (SUCCEEDED(mk->GetDisplayName(bc, nullptr, &disp)) && disp) {
            std::wstring name = disp;
            if (name.find(L"VisualStudio.DTE.") != std::wstring::npos) {
                IUnknown* unk = nullptr;
                if (SUCCEEDED(rot->GetObject(mk, &unk)) && unk) {
                    IDispatch* dte = nullptr;
                    if (SUCCEEDED(unk->QueryInterface(IID_IDispatch, (void**)&dte)) && dte) {
                        DteInfo info;
                        info.dte = dte;
                        Disp d(dte);
                        // çözüm yolu
                        VARIANT sol = d.Get(L"Solution");
                        if (sol.vt == VT_DISPATCH && sol.pdispVal) {
                            Disp ds(sol.pdispVal);
                            VARIANT fn = ds.Get(L"FullName");
                            if (fn.vt == VT_BSTR && fn.bstrVal)
                                info.solutionPath = WideStrToUtf8(fn.bstrVal);
                            if (fn.vt == VT_BSTR) VariantClear(&fn);
                        }
                        VariantClear(&sol);
                        // ana pencere
                        VARIANT mw = d.Get(L"MainWindow");
                        if (mw.vt == VT_DISPATCH && mw.pdispVal) {
                            Disp dmw(mw.pdispVal);
                            VARIANT hw = dmw.Get(L"HWnd");
                            if (hw.vt == VT_I4) info.hwnd = (HWND)(INT_PTR)hw.lVal;
                            VariantClear(&hw);
                        }
                        VariantClear(&mw);
                        // pid
                        VARIANT pidv = d.Get(L"ProcessID");
                        if (pidv.vt == VT_I4) info.pid = (DWORD)pidv.lVal;
                        VariantClear(&pidv);
                        out.push_back(info);
                    }
                    unk->Release();
                }
            }
            CoTaskMemFree(disp);
        }
        mk->Release();
    }
    if (em) em->Release();
    rot->Release();
    bc->Release();
}

// çözümü eşleşen DTE'yi bul (slnPath boşsa ilk örneği al). Eşleşmeyenler serbest.
static bool FindDteForSolution(const std::string& slnPath, DteInfo& out) {
    std::vector<DteInfo> list;
    CollectDteFromROT(list);
    bool found = false;
    for (auto& it : list) {
        bool match = !found && ((slnPath.empty() && it.dte) || SamePathCI(it.solutionPath, slnPath));
        if (match) { out = it; found = true; }
        else if (it.dte) it.dte->Release();
    }
    return found;
}

// pencereyi öne getir (AttachThreadInput dansı — M2God BringToFront)
static void BringToFront(HWND h) {
    if (!h || !IsWindow(h)) return;
    HWND fg = GetForegroundWindow();
    DWORD myT = GetCurrentThreadId(), curT = 0, fgT = 0;
    if (fg) fgT = GetWindowThreadProcessId(fg, nullptr);
    curT = GetWindowThreadProcessId(h, nullptr);
    if (fg && fg != h) AttachThreadInput(myT, fgT, TRUE);
    AttachThreadInput(myT, curT, TRUE);
    ShowWindow(h, SW_RESTORE);
    SetForegroundWindow(h);
    BringWindowToTop(h);
    AttachThreadInput(myT, curT, FALSE);
    if (fg && fg != h) AttachThreadInput(myT, fgT, FALSE);
}

// DTE ile: belge aç/yetkinleştir + Edit.GoTo <satır>
static bool DteGotoLine(IDispatch* dte, HWND hwnd, const std::string& filePath, int line) {
    BringToFront(hwnd);
    Sleep(180);
    std::wstring file = Utf8ToWideStr(filePath);
    Disp d(dte);
    // 1) belge ZATEN AÇIK MI? → Documents koleksiyonunda tam yolla ara + Activate
    bool activated = false;
    VARIANT docsV = d.Get(L"Documents");
    if (docsV.vt == VT_DISPATCH && docsV.pdispVal) {
        Disp docs(docsV.pdispVal);
        VARIANT cntV = docs.Get(L"Count");
        int cnt = (cntV.vt == VT_I4) ? cntV.lVal : 0;
        VariantClear(&cntV);
        for (int i = 1; i <= cnt && !activated; i++) {
            VARIANT idx; VariantInit(&idx); idx.vt = VT_I4; idx.lVal = i;
            VARIANT itv = docs.Call(L"Item", &idx, 1);
            VariantClear(&idx);
            if (itv.vt == VT_DISPATCH && itv.pdispVal) {
                Disp it(itv.pdispVal);
                VARIANT fnv = it.Get(L"FullName");
                std::wstring fn = Disp::Str(fnv);
                if (fnv.vt == VT_BSTR) VariantClear(&fnv);
                if (!fn.empty() && _wcsicmp(fn.c_str(), file.c_str()) == 0) {
                    it.Call(L"Activate");
                    activated = true;
                }
            }
            VariantClear(&itv);
        }
    }
    VariantClear(&docsV);
    // 2) açık değilse → ItemOperations.OpenFile
    if (!activated) {
        VARIANT a1 = Disp::BStr(file.c_str());
        VARIANT iov = d.Get(L"ItemOperations");
        if (iov.vt == VT_DISPATCH && iov.pdispVal) {
            Disp dIo(iov.pdispVal);
            dIo.Call(L"OpenFile", &a1, 1);
            activated = true;
        }
        VariantClear(&a1); VariantClear(&iov);
    }
    // 3) doğrula: ActiveDocument gerçekten hedef mi? (VS geç yanıt verirse bekle)
    for (int attempt = 0; attempt < 3; attempt++) {
        VARIANT ad = d.Get(L"ActiveDocument");
        std::wstring adName;
        if (ad.vt == VT_DISPATCH && ad.pdispVal) {
            Disp da(ad.pdispVal);
            VARIANT fn = da.Get(L"FullName");
            adName = Disp::Str(fn);
            if (fn.vt == VT_BSTR) VariantClear(&fn);
        }
        VariantClear(&ad);
        if (adName.empty() || _wcsicmp(adName.c_str(), file.c_str()) == 0) break;
        Sleep(250);
    }
    // 4) satıra git: ExecuteCommand("Edit.GoTo", "123")
    wchar_t ln[16]; swprintf(ln, 16, L"%d", line);
    VARIANT c1 = Disp::BStr(L"Edit.GoTo");
    VARIANT c2 = Disp::BStr(ln);
    VARIANT args[2] = { c1, c2 };
    d.Call(L"ExecuteCommand", args, 2);
    VariantClear(&c1); VariantClear(&c2);
    return true;
}

// DTE yoksa: devenv /edit <dosya> → Ctrl+G <satır> Enter (klavye enjeksiyonu)
static std::string DevenvExeOfRunningInstance() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return "";
    PROCESSENTRY32W pe = { sizeof(pe) };
    std::string out;
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, L"devenv.exe") == 0) {
                HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
                if (hp) {
                    wchar_t buf[MAX_PATH * 2] = { 0 }; DWORD sz = MAX_PATH * 2;
                    if (QueryFullProcessImageNameW(hp, 0, buf, &sz)) out = WideStrToUtf8(buf);
                    CloseHandle(hp);
                    if (!out.empty()) break;
                }
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return out;
}
static HWND MainHwndOfDevenv() {
    struct P { HWND found; } p{ nullptr };
    EnumWindows([](HWND h, LPARAM lp) -> BOOL {
        P* pp = (P*)lp;
        wchar_t cls[128] = { 0 };
        GetClassNameW(h, cls, 128);
        if ((wcsstr(cls, L"HwndWrapper") == cls || wcscmp(cls, L"windowsApp") == 0) &&
            IsWindowVisible(h) && GetWindowTextLengthW(h) > 0) {
            DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
            HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (hp) {
                wchar_t buf[MAX_PATH] = { 0 }; DWORD sz = MAX_PATH;
                if (QueryFullProcessImageNameW(hp, 0, buf, &sz) &&
                    _wcsicmp(buf + (sz >= 11 ? sz - 11 : 0), L"devenv.exe") == 0)
                    pp->found = h;
                CloseHandle(hp);
            }
        }
        return pp->found == nullptr;
    }, (LPARAM)&p);
    return p.found;
}
static bool KeyboardGotoLine(const std::string& devenv, const std::string& filePath, int line) {
    if (devenv.empty() || !FileExistsA(devenv)) return false;
    std::wstring args = L"/edit \"" + Utf8ToWideStr(filePath) + L"\"";
    HINSTANCE h = ShellExecuteW(nullptr, L"open", Utf8ToWideStr(devenv).c_str(),
                                args.c_str(), nullptr, SW_SHOWNORMAL);
    if ((INT_PTR)h <= 32) return false;
    Sleep(1400);   // VS belgeyi açsın + sekmeyi etkinleştirsin
    HWND vs = MainHwndOfDevenv();
    if (vs) BringToFront(vs);
    Sleep(200);
    // Ctrl+G → satır numarası → Enter
    INPUT in[48] = { 0 };
    int idx = 0;
    auto key = [&](WORD vk, BOOL up) {
        if (idx >= 46) return;
        in[idx].type = INPUT_KEYBOARD;
        in[idx].ki.wVk = vk;
        in[idx].ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
        idx++;
    };
    key(VK_CONTROL, FALSE); key('G', FALSE); key('G', TRUE); key(VK_CONTROL, TRUE);
    char buf[16]; snprintf(buf, sizeof buf, "%d", line);
    for (char* c = buf; *c; c++) key((WORD)(0x30 + (*c - '0')), FALSE), key((WORD)(0x30 + (*c - '0')), TRUE);
    key(VK_RETURN, FALSE); key(VK_RETURN, TRUE);
    SendInput((UINT)idx, in, sizeof(INPUT));
    return true;
}

bool GotoFileLine(const std::string& slnPath, const std::string& filePath, int line,
                  std::string* status) {
    auto setSt = [&](const std::string& s) { if (status) *status = s; };
    if (line <= 0 || filePath.empty()) { setSt("VS: hedef satir gecersiz"); return false; }
    if (!FileExistsA(filePath)) { setSt("VS: dosya yok: " + filePath); return false; }

    // COM başlat (zaten açıksa sessizce devam)
    HRESULT hrCo = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    bool doCoUninit = SUCCEEDED(hrCo);

    bool ok = false;
    DteInfo dte;
    bool have = FindDteForSolution(slnPath, dte);
    if (!have) {
        // başka bir VS örneği çalışıyor mu? (farklı çözüm açık olabilir)
        std::string runningDv = DevenvExeOfRunningInstance();
        // hiç VS yok + çözüm mevcut → çözümü AÇ + DTE'nin ROT'a kaydolmasını bekle
        if (runningDv.empty() && !slnPath.empty() && FileExistsA(slnPath)) {
            std::string used, lerr;
            LaunchSolutionInVS(slnPath, 0, &used, &lerr);
            for (int i = 0; i < 20 && !have; i++) {
                Sleep(1000);
                have = FindDteForSolution(slnPath, dte);
            }
            if (have) runningDv = DevenvExeOfRunningInstance();
        }
        // DTE kaydı yok (yönetici farkı vb.) veya başka çözüm açık → klavye modu:
        // devenv /edit ÇALIŞAN örnekte dosyayı açar (M2God Faz 2.22 yedeği)
        if (!have) {
            std::string dv = runningDv.empty() ? DevenvExeOfRunningInstance() : runningDv;
            if (KeyboardGotoLine(dv, filePath, line)) {
                setSt("VS: " + BaseNameA(filePath) + " satir " + std::to_string(line) + " (klavye modu)");
                ok = true;
            } else {
                setSt("VS: DTE baglanamadi / devenv yok — cozum elle acin: " + slnPath);
            }
        }
    }
    if (have) {
        DteGotoLine(dte.dte, dte.hwnd, filePath, line);
        setSt("VS: " + BaseNameA(filePath) + " satir " + std::to_string(line));
        ok = true;
    }
    if (have && dte.dte) dte.dte->Release();
    if (doCoUninit) CoUninitialize();
    return ok;
}

#else   // !_WIN32 — Wine dışı Unix derlemesi (birim testler): zarif bozulma

bool GotoFileLine(const std::string& slnPath, const std::string& filePath, int line,
                  std::string* status) {
    (void)slnPath; (void)filePath; (void)line;
    if (status) *status = "VS: entegrasyon yalniz Windows'ta";
    return false;
}

#endif

} // namespace vsint
