// ============================================================================
//  buildint.cpp — DERLEME MERKEZİ çekirdeği (v8.2)
//  MSBuild keşfi + kuyruk + kare-başı durum makinesi (thread YOK) + log.
//  Saf mantık parçaları (kuyruk kurma, çıktı tahmini, komut satırı, özet
//  ayrıştırma) Linux'ta da derlenir ve test edilir (tests/test_v82_logic.cpp).
// ============================================================================
#include "buildint.h"
#include "imgod.h"
#include "vsint.h"          // FindInstalledVS → MSBuild yolu türetimi
#include <sstream>
#include <chrono>
#include <cstring>
#include <cstdlib>
#include <ctime>

#ifdef _WIN32
#include <windows.h>
#endif

namespace buildint {

// ---------------------------------------------------------------------------
//  yardımcılar
// ---------------------------------------------------------------------------
static std::string EnvOf(const char* name) {
#ifdef _WIN32
    // Wine/Windows: geniş karakter — yol Türkçe/boşluklu klasörde de doğru
    DWORD n = GetEnvironmentVariableW(Utf8ToWideStr(name).c_str(), nullptr, 0);
    if (n == 0) return "";
    std::wstring w(n, L'\0');
    GetEnvironmentVariableW(Utf8ToWideStr(name).c_str(), &w[0], n);
    while (!w.empty() && w.back() == L'\0') w.pop_back();
    return WideStrToUtf8(w);
#else
    const char* v = getenv(name);
    return v ? v : "";
#endif
}

#ifdef _WIN32
static bool HasExtCI(const std::string& path, const char* ext) {
    size_t n = strlen(ext);
    if (path.size() < n) return false;
    for (size_t i = 0; i < n; i++)
        if (tolower((unsigned char)path[path.size() - n + i]) != tolower((unsigned char)ext[i]))
            return false;
    return true;
}
#endif

static std::string LowerAll(std::string s) {
    for (auto& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

#ifdef _WIN32
static std::string NowStamp() {
    // dosya adı dostu damga: 20261209-143205
    time_t t = time(nullptr);
    struct tm* tmv = localtime(&t);
    if (!tmv) return "0";
    char b[32];
    snprintf(b, sizeof b, "%04d%02d%02d-%02d%02d%02d",
             tmv->tm_year + 1900, tmv->tm_mon + 1, tmv->tm_mday,
             tmv->tm_hour, tmv->tm_min, tmv->tm_sec);
    return b;
}
#endif

// ---------------------------------------------------------------------------
//  MSBuild keşfi
// ---------------------------------------------------------------------------
bool FakeMode() { return !EnvOf("IMOD_FAKE_MSBUILD").empty(); }

std::vector<MSBuildInfo> FindMSBuilds() {
    std::vector<MSBuildInfo> out;

    // 0) TEST KANCASI: IMOD_FAKE_MSBUILD → gerçek keşif atlanır (Wine e2e)
    if (FakeMode()) {
        MSBuildInfo f;
        f.path = EnvOf("IMOD_FAKE_MSBUILD");
        // göreli ad (ör. "fakebuild.cmd") → cmd.exe sln dizininde arar;
        // mutlak yola çevir: önce exe dizini, sonra cwd
        if (f.path.find('\\') == std::string::npos && f.path.find('/') == std::string::npos) {
            if (!g_exeDirA.empty()) {
                std::string p2 = JoinPathA(g_exeDirA, f.path);
                if (FileExistsA(p2)) f.path = p2;
            }
            if (f.path.find('\\') == std::string::npos && f.path.find('/') == std::string::npos) {
                if (FileExistsA(f.path)) {
#ifdef _WIN32
                    char buf[512] = {};
                    if (GetCurrentDirectoryA(sizeof buf, buf))
                        f.path = std::string(buf) + "\\" + f.path;
#endif
                }
            }
        }
        f.year = 0;
        f.note = "IMOD_FAKE_MSBUILD (test kancası)";
        out.push_back(f);
        return out;
    }

#ifdef _WIN32
    // 1) kurulu VS'lerden (vsint::FindInstalledVS = vswhere + klasör yedeği)
    //    <installPath>\MSBuild\Current\Bin\MSBuild.exe  (VS2019/2022)
    //    <installPath>\MSBuild\15.0\Bin\MSBuild.exe     (VS2017)
    for (auto& v : vsint::FindInstalledVS()) {
        const char* subs[] = { "MSBuild\\Current\\Bin\\MSBuild.exe",   // 16.x/17.x
                               "MSBuild\\15.0\\Bin\\MSBuild.exe" };    // 15.x
        for (auto& s : subs) {
            std::string p = JoinPathA(v.installPath, s);
            for (auto& c : p) if (c == '/') c = '\\';
            if (!FileExistsA(p)) continue;
            bool dup = false;
            for (auto& o : out) if (LowerAll(o.path) == LowerAll(p)) dup = true;
            if (dup) continue;
            MSBuildInfo m;
            m.path = p;
            m.year = v.year;                       // vswhere'den gelen yıl (doğru kaynak)
            m.note = "VS" + std::to_string(v.year) + " kurulumu";
            out.push_back(m);
            break;   // bu kurulumdan biri yeter
        }
    }
    // 2) .NET Framework MSBuild (VS kurulu olmasa da sln/vcxproj açar;
    //    C++ araç takımı isterse hata verir — son çare)
    {
        const char* fw[] = { "C:\\Windows\\Microsoft.NET\\Framework64\\v4.0.30319\\MSBuild.exe",
                             "C:\\Windows\\Microsoft.NET\\Framework\\v4.0.30319\\MSBuild.exe" };
        for (auto& p : fw) {
            if (FileExistsA(p)) {
                MSBuildInfo m;
                m.path = p;
                m.year = 0;
                m.note = ".NET Framework MSBuild (son çare)";
                out.push_back(m);
                break;
            }
        }
    }
#endif
    return out;
}

std::string FindMSBuildForYear(int year) {
    auto all = FindMSBuilds();
    if (all.empty()) return "";
    if (FakeMode()) return all[0].path;           // test kancası: yıl filtresi yok
    for (auto& m : all)
        if (m.year == year) return m.path;
    // yıl eşleşmedi → en yeni (yıl sırasına göre; FindInstalledVS 2022→2017 sıralar)
    for (auto& m : all)
        if (m.year > 0) return m.path;
    return all[0].path;                            // .NET yedeği
}

std::string DetectMSBuild(int yearWanted, bool force) {
    static std::string s_cache;
    static bool s_valid = false;
    if (s_valid && !force) return s_cache;
    s_cache = FindMSBuildForYear(yearWanted);
    s_valid = true;
    return s_cache;
}

// ---------------------------------------------------------------------------
//  iş kurucuları (SAF)
// ---------------------------------------------------------------------------
std::string JobLabel(const BuildJob& j) {
    const char* dx = BackendIdA((EditorBackend)j.backend);        // "dx11"...
    std::string dxN;
    for (size_t i = 0; dx[i]; i++) dxN += (i == 0 ? (char)toupper((unsigned char)dx[i]) : dx[i]);
    if (dxN == "Opengl3") dxN = "OpenGL3";
    return dxN + " · " + (j.platform == "x64" ? "x64" : "x86")
         + " · " + j.config;
}

std::vector<BuildJob> MakeJobsSingle(const std::string& sln, const std::string& pn,
                                     int backend, bool x64, bool release, bool dll) {
    std::vector<BuildJob> v;
    BuildJob j;
    j.sln = sln;
    j.projectName = pn;
    j.config = release ? "Release" : "Debug";
    j.platform = x64 ? "x64" : "x86";
    j.backend = backend;
    j.dll = dll;
    j.needSync = true;      // derlemeden ÖNCE tasarımla eşitlen (garanti)
    v.push_back(j);
    return v;
}

std::vector<BuildJob> MakeJobsToplu(const std::string& sln, const std::string& pn,
                                    int backend, bool dll) {
    // Kullanıcı tanımı: "x64 bit x32 bit release, debug şeklinde"
    // sıra: Release|x64 → Release|x86 → Debug|x64 → Debug|x86
    const char* cfgs[2] = { "Release", "Debug" };
    const char* plats[2] = { "x64", "x86" };
    std::vector<BuildJob> v;
    bool first = true;
    for (int c = 0; c < 2; c++)
        for (int p = 0; p < 2; p++) {
            BuildJob j;
            j.sln = sln;
            j.projectName = pn;
            j.config = cfgs[c];
            j.platform = plats[p];
            j.backend = backend;
            j.dll = dll;
            j.needSync = first;      // grubun başında bir kez senkron
            first = false;
            v.push_back(j);
        }
    return v;
}

std::vector<BuildJob> MakeJobsMega(const std::string& sln, const std::string& pn,
                                   bool dll, bool* downgraded) {
    // v8.4 — KULLANICI TANIMI (birebir):
    //   "Mega: Release\dx8\Ad.dll, Release\dx9\Ad.dll, ... Release\dx12\Ad.dll;
    //    aynısı Debug için; hem Debug hem Release derlenecek"
    // → TÜM DX sürümleri, her biri KENDİ klasöründe, iki tip:
    //     DLL : dx8, dx9, dx10, dx11, dx12        (DX8 = Metin2'nin native API'si;
    //          v8.4'te DLL üretimi seçili DX'i kullanır — kısıt KALKTI)
    //     EXE : dx9, dx10, dx11, dx12, opengl3   (EXE şablonu olan motorlar)
    // Sıra kullanıcı listesi gibi: ÖNCE Release grubu (dx8→dx12), SONRA Debug.
    // Her (Cfg,DX) grubunda x86 ÖNCE (kullanıcının alıntıladığı klasöre = ana
    // klasöre), x64 sonra (\x64 alt klasörüne — çakışma yok).
    if (downgraded) *downgraded = false;          // v8.4: düşürme YOK
    const int dllBks[5] = { 5 /*DX8*/, 1 /*DX9*/, 2 /*DX10*/, 0 /*DX11*/, 3 /*DX12*/ };
    const int exeBks[5] = { 1 /*DX9*/, 2 /*DX10*/, 0 /*DX11*/, 3 /*DX12*/, 4 /*OPENGL3*/ };
    const int* bks = dll ? dllBks : exeBks;
    const char* cfgs[2] = { "Release", "Debug" };
    std::vector<BuildJob> v;
    for (int c = 0; c < 2; c++)
        for (int b = 0; b < 5; b++)
            for (int p = 0; p < 2; p++) {
                bool x64 = (p == 1);               // p0 → x86 ÖNCE (kullanıcının
                BuildJob j;                        // alıntıladığı ana klasör yolu);
                j.sln = sln;                       // p1 → x64 SONRA (\x64 alt klasörü)
                j.projectName = pn;
                j.config = cfgs[c];
                j.platform = x64 ? "x64" : "x86";
                j.backend = bks[b];
                j.dll = dll;
                j.outDir = MegaOutDir(sln, j.config, j.backend, x64);
                j.needSync = (p == 0);             // grubun başında bir kez senkron
                v.push_back(j);
            }
    return v;
}

std::string MegaOutDir(const std::string& sln, const std::string& config,
                       int backend, bool x64) {
    // <slnKlasörü>\<Cfg>\<dx>\  |  <slnKlasörü>\<Cfg>\<dx>\x64\  — daima
    // tersbölüştürli ve SONDA ayraçlı (MSBuild OutDir + PredictOutput beklentisi)
    std::string d = DirOfA(sln);
    if (d.empty()) d = ".";
    for (auto& c : d) if (c == '/') c = '\\';
    if (!d.empty() && d.back() != '\\') d += '\\';
    d += config + "\\";
    d += BackendIdA((EditorBackend)backend);
    d += "\\";
    if (x64) d += "x64\\";
    return d;
}

// ---------------------------------------------------------------------------
//  çıktı yolu (SAF)
// ---------------------------------------------------------------------------
std::string PredictOutput(const std::string& slnDir, const std::string& pn,
                          const std::string& config, const std::string& platform,
                          bool dll, const std::string& outDir) {
    // v8.4: outDir doluysa (mega) çıktı oradadır:
    //   <outDir><Ad>.<ext>   (outDir sonunda ayraçlı gelir — MegaOutDir sözleşmesi)
    if (!outDir.empty()) {
        std::string d = outDir;
        for (auto& c : d) if (c == '/') c = '\\';
        if (!d.empty() && d.back() != '\\') d += '\\';
        return d + pn + (dll ? ".dll" : ".exe");
    }
    // MSBuild (Microsoft.Cpp) varsayılan OutDir:
    //   x64   → $(SolutionDir)$(Platform)\$(Configuration)
    //   Win32 → $(SolutionDir)$(Configuration)          (platform klasörü YOK)
    std::string d = slnDir;
    if (!d.empty() && d.back() != '/' && d.back() != '\\') d += "\\";
    if (platform == "x64") d += "x64\\";
    d += config + "\\";
    return d + pn + (dll ? ".dll" : ".exe");
}

static std::string SwapSlashes(std::string s) {
    for (auto& c : s) if (c == '\\') c = '/';
    return s;
}
static std::string ToWinSlashes(std::string s) {
    // cmd.exe / MSBuild konforu: hep tersbölüş (karışık ayraçlı yollar da düzelir)
    for (auto& c : s) if (c == '/') c = '\\';
    return s;
}

std::string FindOutputOnDisk(const BuildJob& j) {
    std::string slnDir = DirOfA(j.sln);
    std::string main = PredictOutput(slnDir, j.projectName, j.config, j.platform,
                                     j.dll, j.outDir);
    if (FileExistsA(main)) return main;
    if (FileExistsA(SwapSlashes(main))) return SwapSlashes(main);   // Unix/Wine yolu
    // alternatif uzantı (EXE↔DLL kararsızlığına karşı)
    std::string alt = PredictOutput(slnDir, j.projectName, j.config, j.platform,
                                     !j.dll, j.outDir);
    if (FileExistsA(alt)) return alt;
    if (FileExistsA(SwapSlashes(alt))) return SwapSlashes(alt);
    return "";
}

// ---------------------------------------------------------------------------
//  komut satırı (SAF)
// ---------------------------------------------------------------------------
std::string BuildCommandLine(const std::string& msbuildPath, const BuildJob& j) {
    std::string s = "\"" + msbuildPath + "\" \"" + j.sln + "\""
         + " -p:Configuration=" + j.config
         + " -p:Platform=" + j.platform;
    // v8.4: mega OutDir — sondaki \ çiftlenir: Windows arg ayrıştırıcısında
    // "...\dx8\\" → değer "...\dx8\" olur (tek \ tırnağı kaçırırdı)
    if (!j.outDir.empty()) {
        std::string d = j.outDir;
        for (auto& c : d) if (c == '/') c = '\\';
        if (!d.empty() && d.back() == '\\') d += '\\';
        s += " -p:OutDir=\"" + d + "\"";
    }
    s += " -m -v:m -nologo -nr:false";
    return s;
}

// ---------------------------------------------------------------------------
//  özet ayrıştırma (SAF)
// ---------------------------------------------------------------------------
BuildSummary ParseSummary(const std::string& logText) {
    // MSBuild -v:m özeti (TR/EN):
    //   "    0 Uyarı"  "    3 Hata"      (MSBuild 16 TR)
    //   "    0 Warning(s)"  "    3 Error(s)"
    // ayrıca satır içi " : error C2065:" sayacı (özet satırı yoksa bile)
    BuildSummary s;
    std::istringstream iss(logText);
    std::string line;
    while (std::getline(iss, line)) {
        // satır sonu \r temizle
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        std::string lo = LowerAll(line);
        // özet satırları: "X Uyarı(lar)" / "X Warning(s)" / "X Hata(lar)" / "X Error(s)"
        if (lo.find("uyar") != std::string::npos || lo.find("warning(s)") != std::string::npos ||
            lo.find("hata") != std::string::npos || lo.find("error(s)") != std::string::npos) {
            int num = 0; size_t i = 0;
            for (; i < line.size() && !(line[i] >= '0' && line[i] <= '9'); i++) {}
            for (; i < line.size() && line[i] >= '0' && line[i] <= '9'; i++)
                num = num * 10 + (line[i] - '0');
            bool isErr = lo.find("hata") != std::string::npos || lo.find("error(s)") != std::string::npos;
            if (lo.find("uyar") != std::string::npos || lo.find("warning(s)") != std::string::npos) {
                s.warnings = num; s.hasSummaryLine = true;
            } else if (isErr) {
                s.errors = num; s.hasSummaryLine = true;
            }
        }
        // satır içi hata sayaçları ("error C2065", " error MSB3073")
        if (lo.find(": error") != std::string::npos && !s.hasSummaryLine)
            s.errors++;
        if (lo.find(": warning") != std::string::npos && !s.hasSummaryLine)
            s.warnings++;
    }
    return s;
}

// ---------------------------------------------------------------------------
//  durum makinesi (tek iş parçacığı — UI karesi başına Tick)
// ---------------------------------------------------------------------------
static std::vector<BuildJob>   s_jobs;
static std::vector<JobResult>  s_results;
static int                     s_cur = -1;
static State                   s_state = State::Idle;
static std::function<bool(int, std::string&)> s_syncFn;
static std::string             s_logTail;      // son ~40 satır
static std::string             s_logFull;      // çalışan işin tamamı
static std::string             s_logPath;
static std::chrono::steady_clock::time_point s_t0;
static int                     s_yearHint = 2019;   // UI'nin seçtiği VS yılı (MSBuild keşimi)

static FILE*  s_logFile = nullptr;   // çalışan işin log dosyası (taşınabilir)

#ifdef _WIN32
static PROCESS_INFORMATION s_pi = {};
static HANDLE s_hPipeR = nullptr;   // msbuild stdout+stderr okuma ucu
static HANDLE s_hPipeW = nullptr;
#endif

static void AppendTail(const std::string& chunk) {
    s_logFull += chunk;
    if (s_logFile) { fputs(chunk.c_str(), s_logFile); fflush(s_logFile); }
    // kuyruğu son ~40 satıra indir
    std::istringstream iss(s_logFull);
    std::vector<std::string> lines;
    std::string l;
    while (std::getline(iss, l)) lines.push_back(l);
    if (lines.size() > 40) lines.erase(lines.begin(), lines.end() - 40);
    s_logTail.clear();
    for (size_t i = 0; i < lines.size(); i++) {
        s_logTail += lines[i];
        if (i + 1 < lines.size()) s_logTail += "\n";
    }
}

void SetSyncFn(const std::function<bool(int, std::string&)>& fn) { s_syncFn = fn; }
void SetYearHint(int year) { s_yearHint = year; }   // MSBuild bu VS yılıyla aranır

bool Start(const std::vector<BuildJob>& jobs, std::string* err) {
    if (err) err->clear();
    if (s_state == State::NeedSync || s_state == State::Building) {
        if (err) *err = "Derleme sürüyor — önce iptal edin veya bitmesini bekleyin";
        return false;
    }
    if (jobs.empty()) {
        if (err) *err = "Kuyruk boş";
        return false;
    }
    s_jobs = jobs;
    s_results.assign(jobs.size(), JobResult());
    s_cur = 0;
    s_state = State::NeedSync;
    s_logTail.clear();
    s_logFull.clear();
    s_logPath.clear();
    return true;
}

void Clear() {
    // yalnız çalışmıyorken: sonuç tablosunu boşalt, Idle'a dön
    if (s_state == State::NeedSync || s_state == State::Building) return;
    s_jobs.clear();
    s_results.clear();
    s_cur = -1;
    s_state = State::Idle;
    s_logTail.clear();
    s_logFull.clear();
    s_logPath.clear();
}

void Cancel() {
    if (s_state == State::Idle) return;
#ifdef _WIN32
    if (s_pi.hProcess) { TerminateProcess(s_pi.hProcess, (UINT)-1); }
    if (s_logFile) { fclose(s_logFile); s_logFile = nullptr; }
    if (s_pi.hProcess) { CloseHandle(s_pi.hProcess); s_pi.hProcess = nullptr; }
    if (s_pi.hThread)  { CloseHandle(s_pi.hThread);  s_pi.hThread = nullptr; }
    if (s_hPipeR) { CloseHandle(s_hPipeR); s_hPipeR = nullptr; }
    if (s_hPipeW) { CloseHandle(s_hPipeW); s_hPipeW = nullptr; }
#endif
    if (s_cur >= 0 && s_cur < (int)s_results.size())
        s_results[s_cur].status = JobStatus::Cancelled;
    for (size_t i = s_cur + 1; i < s_results.size(); i++)
        s_results[i].status = JobStatus::Cancelled;
    s_state = State::Done;
}

bool IsRunning() { return s_state == State::NeedSync || s_state == State::Building; }
State GetState() { return s_state; }
int  CurrentIndex() { return IsRunning() ? s_cur : -1; }
const std::vector<BuildJob>& Jobs() { return s_jobs; }
const std::vector<JobResult>& Results() { return s_results; }
std::string LogTail() { return s_logTail; }
int OkCount() {
    int n = 0;
    for (auto& r : s_results) if (r.status == JobStatus::Ok) n++;
    return n;
}
int FailCount() {
    int n = 0;
    for (auto& r : s_results)
        if (r.status == JobStatus::Failed || r.status == JobStatus::SyncFailed ||
            r.status == JobStatus::Cancelled) n++;
    return n;
}
float Progress() {
    if (s_jobs.empty()) return 0.0f;
    int done = 0;
    for (auto& r : s_results)
        if (r.status != JobStatus::Pending && r.status != JobStatus::Running) done++;
    return (float)done / (float)s_jobs.size();
}
std::string StatusLine() {
    if (s_state == State::NeedSync && s_cur >= 0 && s_cur < (int)s_jobs.size())
        return "[" + std::to_string(s_cur + 1) + "/" + std::to_string(s_jobs.size()) + "] "
             + JobLabel(s_jobs[s_cur]) + " — proje senkronlanıyor...";
    if (s_state == State::Building && s_cur >= 0 && s_cur < (int)s_jobs.size())
        return "[" + std::to_string(s_cur + 1) + "/" + std::to_string(s_jobs.size()) + "] "
             + JobLabel(s_jobs[s_cur]) + " — MSBuild çalışıyor...";
    if (s_state == State::Done && !s_results.empty())
        return "BİTTİ: " + std::to_string(OkCount()) + " OK / "
             + std::to_string(FailCount()) + " sorunlu (" + std::to_string(s_jobs.size()) + " iş)";
    return "";
}

#ifdef _WIN32
// ---------------------------------------------------------------------------
//  süreç yardımcıları (yalnız Windows/Wine)
// ---------------------------------------------------------------------------
// çocuk ortamı = mevcut ortam + IMOD_BUILD_* (sahte MSBuild çıktı yaratır;
// gerçek MSBuild için zararsız ek değişkenler)
static std::wstring BuildEnvBlock(const std::vector<std::pair<std::string, std::string>>& extra) {
    std::wstring block;
    LPWCH env = GetEnvironmentStringsW();
    if (env) {
        LPWCH p = env;
        while (*p) {
            size_t len = wcslen(p);
            // IMOD_BUILD_* kopyasız atla (yenisini sona ekleyeceğiz)
            if (wcsncmp(p, L"IMOD_BUILD_", 11) != 0) {
                block.append(p, len);
                block += L'\0';
            }
            p += len + 1;
        }
        FreeEnvironmentStringsW(env);
    }
    for (auto& kv : extra) {
        block += Utf8ToWideStr(kv.first) + L"=" + Utf8ToWideStr(kv.second) + L'\0';
    }
    block += L'\0';
    return block;
}

static bool SpawnBuild(const BuildJob& j, std::string& err) {
    std::string msb = DetectMSBuild(s_yearHint, false);   // önbellek (UI yılı)
    if (msb.empty()) msb = FindMSBuildForYear(s_yearHint);
    if (msb.empty()) msb = FindMSBuildForYear(2019);
    if (msb.empty()) {
        err = "MSBuild bulunamadı (VS2019 kurulu mu? vswhere + klasör taraması başarısız)";
        return false;
    }
    std::string slnWin = ToWinSlashes(j.sln);          // karisik ayracli sln -> hep tersbolus
    std::string outWin = ToWinSlashes(PredictOutput(DirOfA(slnWin), j.projectName,
                                                   j.config, j.platform, j.dll, j.outDir));
    std::string cmdline = BuildCommandLine(msb, j);
    // .cmd/.bat sahtesi → cmd.exe /c ile sar (CreateProcess .bat'ı kendisi
    // çalıştırmaz; test kancası böyle hem exe hem cmd olabilir)
    std::string launch = cmdline;
    bool isScript = HasExtCI(msb, ".cmd") || HasExtCI(msb, ".bat");
    if (isScript) {
        std::string comspec = EnvOf("COMSPEC");
        if (comspec.empty()) comspec = "cmd.exe";
        // doğru biçim:  cmd /c ""C:\yol\fake.cmd" <iş argümanları>"
        // (OutDir içeren işlerde argümanlar yalnız log'a yazılır — sahte
        //  MSBuild çıktı yerini IMOD_BUILD_OUT ortam değişkeninden alır)
        std::string jobArgs = "\"" + slnWin + "\" -p:Configuration=" + j.config +
                              " -p:Platform=" + j.platform;
        if (!j.outDir.empty()) {
            std::string d = ToWinSlashes(j.outDir);
            if (!d.empty() && d.back() == '\\') d += '\\';
            jobArgs += " -p:OutDir=\"" + d + "\"";
        }
        jobArgs += " -m -v:m -nologo -nr:false";
        launch = "\"" + comspec + "\" /c \"\"" + msb + "\" " + jobArgs + "\"";
    } else {
        // gercek MSBuild: ikinci tirnakli arguman (sln) normalize
        size_t q1 = launch.find('"');
        size_t q2 = launch.find('"', q1 + 1);
        size_t q3 = launch.find('"', q2 + 1);
        size_t q4 = launch.find('"', q3 + 1);
        if (q3 != std::string::npos && q4 != std::string::npos)
            launch = launch.substr(0, q3 + 1) + slnWin + launch.substr(q4);
    }

    SECURITY_ATTRIBUTES sa = { sizeof(sa), nullptr, TRUE };
    if (!CreatePipe(&s_hPipeR, &s_hPipeW, &sa, 0)) { err = "boru kurulamadı"; return false; }
    SetHandleInformation(s_hPipeR, HANDLE_FLAG_INHERIT, 0);

    // çıktı klasörünü önceden aç (OutDir) — sahte MSBuild IMOD_BUILD_OUT'a
    // yazar; gerçek MSBuild zaten kendisi açar
    {
        std::string outDir = DirOfA(outWin);
        if (!outDir.empty()) MkDirsA(outDir);
    }
    // log klasörü + dosya
    std::string logDir = ToWinSlashes(JoinPathA(DirOfA(slnWin), "build_logs"));
    MkDirsA(logDir);
    std::string tag = LowerAll(JobLabel(j));
    for (auto& c : tag)
        if (c == ' ' || c == '\xc2' || c == '\xb7' || c == '.' || c == '\\') c = '_';   // "·" (utf-8 c2 b7) → _
    s_logPath = JoinPathA(logDir, "build_" + tag + "_" + NowStamp() + ".log");
    s_logFile = fopen(s_logPath.c_str(), "wb");
    s_logFull.clear();
    s_logTail.clear();
    AppendTail("== IMGUI GOD Derleme Merkezi ==\n" + launch + "\n\n");

    STARTUPINFOW si = { sizeof(si) };
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = s_hPipeW;
    si.hStdError = s_hPipeW;
    si.hStdInput = nullptr;

    std::vector<std::pair<std::string, std::string>> extra;
    extra.push_back({ "IMOD_BUILD_OUT", outWin });
    extra.push_back({ "IMOD_BUILD_CFG", j.config });
    extra.push_back({ "IMOD_BUILD_PLAT", j.platform });
    extra.push_back({ "IMOD_BUILD_PRJ", j.projectName });
    extra.push_back({ "IMOD_BUILD_DIR", ToWinSlashes(DirOfA(slnWin)) });
    std::wstring envBlock = BuildEnvBlock(extra);

    std::wstring wcmd = Utf8ToWideStr(launch);
    std::wstring wdir = Utf8ToWideStr(DirOfA(slnWin));
    std::vector<wchar_t> cmdBuf(wcmd.begin(), wcmd.end());
    cmdBuf.push_back(0);
    memset(&s_pi, 0, sizeof s_pi);
    BOOL okc = CreateProcessW(nullptr, cmdBuf.data(), nullptr, nullptr, TRUE,
                              CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT,
                              (LPVOID)envBlock.c_str(),
                              wdir.empty() ? nullptr : wdir.c_str(), &si, &s_pi);
    CloseHandle(s_hPipeW);            // yazma ucu bizde değil — çocukta kalmalı
    s_hPipeW = nullptr;
    if (!okc) {
        DWORD e = GetLastError();
        char b[64]; snprintf(b, sizeof b, " (GetLastError=%lu)", (unsigned long)e);
        err = "MSBuild başlatılamadı: " + msb + b;
        CloseHandle(s_hPipeR); s_hPipeR = nullptr;
        if (s_logFile) { fclose(s_logFile); s_logFile = nullptr; }
        return false;
    }
    s_t0 = std::chrono::steady_clock::now();
    return true;
}

static void DrainPipe() {
    if (!s_hPipeR) return;
    for (;;) {
        DWORD avail = 0;
        if (!PeekNamedPipe(s_hPipeR, nullptr, 0, nullptr, &avail, nullptr) || avail == 0)
            break;
        char buf[4096];
        DWORD n = 0;
        if (!ReadFile(s_hPipeR, buf, (DWORD)(avail < sizeof buf ? avail : sizeof buf), &n, nullptr) || n == 0)
            break;
        AppendTail(std::string(buf, n));
    }
}

static void FinishJob(DWORD exitCode) {
    DrainPipe();
    if (s_hPipeR) { CloseHandle(s_hPipeR); s_hPipeR = nullptr; }
    if (s_pi.hProcess) { CloseHandle(s_pi.hProcess); s_pi.hProcess = nullptr; }
    if (s_pi.hThread)  { CloseHandle(s_pi.hThread);  s_pi.hThread = nullptr; }
    if (s_logFile) { fclose(s_logFile); s_logFile = nullptr; }
    if (s_cur < 0 || s_cur >= (int)s_results.size()) return;
    JobResult& r = s_results[s_cur];
    r.exitCode = (int)exitCode;
    r.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - s_t0).count();
    BuildSummary su = ParseSummary(s_logFull);
    r.errors = su.errors;
    r.warnings = su.warnings;
    r.output = FindOutputOnDisk(s_jobs[s_cur]);
    r.logPath = s_logPath;
    r.status = (exitCode == 0) ? JobStatus::Ok : JobStatus::Failed;
}
#endif // _WIN32

void Tick() {
    if (s_state == State::Idle || s_state == State::Done) return;
    if (s_cur < 0 || s_cur >= (int)s_jobs.size()) { s_state = State::Done; return; }
    const BuildJob& j = s_jobs[s_cur];

    if (s_state == State::NeedSync) {
        bool ok = false;
        std::string err;
        if (j.needSync) {
            if (s_syncFn) ok = s_syncFn(j.backend, err);
            else { ok = false; err = "senkron işlevi bağlanmadı"; }
        } else {
            ok = true;   // senkron gerekmiyor → doğrudan derleme
        }
        if (!ok) {
            JobResult& r = s_results[s_cur];
            r.status = JobStatus::SyncFailed;
            r.seconds = 0;
            r.logPath.clear();
            AppendTail("[SENKRON HATASI] " + err + "\n");
            s_cur++;
            if (s_cur >= (int)s_jobs.size()) { s_state = State::Done; return; }
            s_state = State::NeedSync;
            return;
        }
        std::string serr;
#ifdef _WIN32
        if (!SpawnBuild(j, serr)) {
            JobResult& r = s_results[s_cur];
            r.status = JobStatus::Failed;
            r.seconds = 0;
            AppendTail("[BAŞLATMA HATASI] " + serr + "\n");
            r.logPath = s_logPath;
            if (s_logFile) { fclose(s_logFile); s_logFile = nullptr; }
            s_cur++;
            if (s_cur >= (int)s_jobs.size()) { s_state = State::Done; return; }
            s_state = State::NeedSync;
            return;
        }
        s_state = State::Building;
        s_results[s_cur].status = JobStatus::Running;   // panel: [..] göstergesi
#else
        // Linux birim testleri: derleme yok — iş zarif başarısız
        {
            JobResult& r = s_results[s_cur];
            r.status = JobStatus::Failed;
            AppendTail("[LINUX] MSBuild yalnız Windows/Wine üzerinde çalışır\n");
            s_cur++;
            if (s_cur >= (int)s_jobs.size()) { s_state = State::Done; return; }
            s_state = State::NeedSync;
        }
#endif
        return;
    }

    if (s_state == State::Building) {
#ifdef _WIN32
        DrainPipe();
        DWORD exitCode = 0;
        if (WaitForSingleObject(s_pi.hProcess, 0) == WAIT_OBJECT_0) {
            GetExitCodeProcess(s_pi.hProcess, &exitCode);
            FinishJob(exitCode);
            s_cur++;
            if (s_cur >= (int)s_jobs.size()) { s_state = State::Done; return; }
            s_state = State::NeedSync;    // sonraki iş (needSync'liyse yeniden üret)
        }
#else
        (void)j;
#endif
    }
}

} // namespace buildint
