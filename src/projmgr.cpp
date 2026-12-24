// ============================================================================
//  projmgr.cpp — Proje Yöneticisi uygulaması
// ============================================================================
#include "projmgr.h"
#include "imgod.h"
#include "sdkint.h"
#include "vsint.h"
#include "codegen.h"
#include "forms.h"
#include "json.h"
#include <ctime>
#include <cstdlib>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>     // ShellExecuteW — klasör açma
#endif

namespace projmgr {

static std::vector<ProjectEntry> s_hist;
static bool s_loaded = false;
static int  s_active = -1;            // v7.1: aktif proje indeksi
bool  g_autoSync = true;              // v7.1: otomatik senkron AÇIK
double AUTOSYNC_DELAY = 1.0;          // değişimden sonra bekleme (sn)
static double s_dirtySince = -1.0;    // değişim başlangıcı (AutoSyncTick)
static bool   s_lastSyncOk = false;
static std::string s_lastSyncTime;    // "14:32:05"
static std::string s_lastSyncMsg;

// ---------------------------------------------------------------------------
//  v7.1 — aktif proje
void SetActive(int idx) {
    if (idx >= 0 && idx < (int)History().size()) s_active = idx;
    else s_active = -1;
}
void SetActiveByDir(const std::string& dir) {
    if (dir.empty()) { s_active = -1; return; }
    auto& h = History();
    for (size_t i = 0; i < h.size(); i++)
        if (h[i].dir == dir) { s_active = (int)i; return; }
    s_active = -1;
}
ProjectEntry* ActiveProject() {
    auto& h = History();
    if (s_active < 0 || s_active >= (int)h.size()) return nullptr;
    return &h[s_active];
}
std::string ActiveDir() {
    ProjectEntry* p = ActiveProject();
    return p ? p->dir : std::string();
}

bool SyncActiveProject(std::string* status, std::string* err) {
    if (status) status->clear();
    if (err) err->clear();
    ProjectEntry* p = ActiveProject();
    if (!p) {
        if (err) *err = "aktif proje yok";
        return false;
    }
    if (!FileExistsA(JoinPathA(p->dir, p->name + ".vcxproj"))) {
        // klasör kaybolduysa senkron anlamsız — aktifliği düşür
        if (err) *err = "proje klasoru yok: " + p->dir;
        SetActiveByDir("");
        return false;
    }
    if (!sdkint::IsInstalled()) {
        std::string ierr;
        sdkint::InstallFromEditor(&ierr);
        if (!sdkint::IsInstalled()) {
            if (err) *err = "ImGui SDK yok (" + ierr + ")";
            return false;
        }
    }
    // 1) tasarım verisi → Forms.info + FormN.info (proje klasörüne)
    forms::SaveFolderProject(p->dir);
    // 2) kod → gövdeler korunarak yeniden üret
    if (!UpdateProject(*p, err)) {
        s_lastSyncOk = false;
        s_lastSyncTime = NowStr();
        s_lastSyncMsg = err && !err->empty() ? *err : "senkron basarisiz";
        if (status) *status = s_lastSyncMsg;
        return false;
    }
    // özet (UpdateProject → ParkActiveToModel çağrıldı: modeller güncel)
    int nForm = (int)forms::Count();
    int nObj = 0;
    for (size_t i = 0; i < forms::Count(); i++)
        nObj += (int)forms::At(i)->model.ctrls.size();
    s_lastSyncOk = true;
    s_lastSyncTime = NowStr();
    s_lastSyncMsg = std::to_string(nForm) + " form, " + std::to_string(nObj) + " nesne";
    if (status) *status = p->name + ": " + s_lastSyncMsg;
    return true;
}

void AutoSyncTick(double now, bool designDirty) {
    if (!g_autoSync) return;
    if (!ActiveProject()) { s_dirtySince = -1.0; return; }
    if (!designDirty) { s_dirtySince = -1.0; return; }   // kirli değil → iş yok
    if (s_dirtySince < 0.0) s_dirtySince = now;
    // KRİTİK: dirty bayrağı "kaydedilmemiş değişiklik VAR" demektir, "şu an
    // değişiyor" demek DEĞİLDİR. İlk değişimden AUTOSYNC_DELAY sn sonra (kullanıcı
    // Ctrl+S basmasa bile!) senkron yazılır. Senkron → SaveFolderProject →
    // dirty=false; değişim sürüyorsa bayrak yeniden doğar → yeni tur.
    if (now - s_dirtySince >= AUTOSYNC_DELAY) {
        std::string st, er;
        SyncActiveProject(&st, &er);
        s_dirtySince = -1.0;
    }
}

std::string SyncStatusText() {
    ProjectEntry* p = ActiveProject();
    if (!p) return "";
    // Not: \xe2\x9c\x93 (✓) varsayılan ImGui fontunda YOK — "?" basılır.
    // ASCII güvenli: [OK] / [X].
    if (s_lastSyncTime.empty()) return "Senkron: " + p->name + " (hazir)";
    return std::string("Senkron: ") + p->name + (s_lastSyncOk ? " [OK] " : " [X] ") +
           s_lastSyncTime + " — " + s_lastSyncMsg;
}

// ---------------------------------------------------------------------------
//  yardımcılar
std::string NowStr() {
    time_t t = time(nullptr);
    tm lt = *localtime(&t);
    char b[32];
    snprintf(b, sizeof b, "%04d-%02d-%02d %02d:%02d",
             lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday, lt.tm_hour, lt.tm_min);
    return b;
}

std::string SanitizeName(const std::string& in) {
    std::string s = TrimA(in);
    std::string out;
    for (unsigned char c : s) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '_' || c == '-' || (c >= 128))
            out += (char)c;
        else
            out += '_';
    }
    while (!out.empty() && (out.back() == '_' || out.back() == '-')) out.pop_back();
    return out;
}

bool IsValidName(const std::string& in) {
    std::string s = SanitizeName(in);
    if (s.empty()) return false;
    if ((s[0] >= '0' && s[0] <= '9')) return false;   // sayıyla başlamasın
    return true;
}

std::string DefaultLocation() {
    const char* up = getenv("USERPROFILE");
    if (up && *up) return JoinPathA(std::string(up), "Documents");
    const char* home = getenv("HOME");
    if (home && *home) return std::string(home);
    return ".";
}

// ---------------------------------------------------------------------------
//  geçmiş: %APPDATA%\imgui_sdk\editor\projects.json
static std::string HistoryPath() {
    std::string root = sdkint::SdkRoot();
    if (root.empty()) return "";
    return JoinPathA(root, "editor/projects.json");
}

static std::string W2A(const std::wstring& w) { return WideStrToUtf8(w); }

void ReloadHistory() {
    s_hist.clear();
    s_loaded = true;
    std::string p = HistoryPath();
    if (p.empty()) return;
    std::string txt;
    if (!ReadFileTextA(p, txt)) return;
    bool ok = false;
    json::Value v = json::Parse(txt, &ok);
    if (!ok || !v.IsArr()) return;
    for (auto& it : v.arr) {
        ProjectEntry e;
        e.name      = W2A(it.Get(L"name").AsStr());
        e.dir       = W2A(it.Get(L"dir").AsStr());
        e.sln       = W2A(it.Get(L"sln").AsStr());
        e.created   = W2A(it.Get(L"created").AsStr());
        e.lastOpened= W2A(it.Get(L"lastOpened").AsStr(L"-"));
        e.vsYear    = (int)it.Get(L"vsYear").AsNum(2019);
        e.backend   = (int)it.Get(L"backend").AsNum(0);
        e.themeId   = (int)it.Get(L"themeId").AsNum(0);
        if (!e.name.empty() && !e.dir.empty()) s_hist.push_back(e);
    }
}

void SaveHistory() {
    std::string p = HistoryPath();
    if (p.empty()) return;
    std::string dir = DirOfA(p);
    MkDirsA(dir);
    json::Value root = json::Value::MakeArr();
    for (auto& e : s_hist) {
        json::Value o = json::Value::MakeObj();
        json::SetS(o, "name", e.name);
        json::SetS(o, "dir", e.dir);
        json::SetS(o, "sln", e.sln);
        json::SetS(o, "created", e.created);
        json::SetS(o, "lastOpened", e.lastOpened.empty() ? "-" : e.lastOpened);
        json::SetN(o, "vsYear", e.vsYear);
        json::SetN(o, "backend", e.backend);
        json::SetN(o, "themeId", e.themeId);
        root.Push(o);
    }
    WriteFileTextA(p, json::Stringify(root));
}

std::vector<ProjectEntry>& History() {
    if (!s_loaded) ReloadHistory();
    return s_hist;
}
size_t Count() { return History().size(); }

void Remove(size_t idx) {
    if (idx >= s_hist.size()) return;
    s_hist.erase(s_hist.begin() + idx);
    SaveHistory();
}

void RemoveMissing() {
    bool ch = false;
    for (size_t i = 0; i < s_hist.size(); ) {
        if (!FileExistsA(s_hist[i].dir)) { s_hist.erase(s_hist.begin() + i); ch = true; }
        else i++;
    }
    if (ch) SaveHistory();
}

// ---------------------------------------------------------------------------
//  PROJE OLUŞTUR — kalp: isim gir → tam VS2019 çözümü doğsun
bool CreateProject(const CreateParams& p, std::string* err) {
    if (err) err->clear();

    // 1) ad doğrula
    if (!IsValidName(p.name)) {
        if (err) *err = "gecerli bir proje adi girin (harf ile baslar, bos degil)";
        return false;
    }
    std::string name = SanitizeName(p.name);

    // 2) klasör
    std::string folder = TrimA(p.folder);
    if (folder.empty()) folder = DefaultLocation();
    if (!MkDirsA(folder)) {
        if (err) *err = "klasor olusturulamadi: " + folder;
        return false;
    }
    std::string projDir = JoinPathA(folder, name);
    if (FileExistsA(JoinPathA(projDir, name + ".vcxproj"))) {
        if (err) *err = "bu klasorde zaten " + name + " projesi var: " + projDir;
        return false;
    }

    // 3) SDK garantisi — %APPDATA%\imgui_sdk kurulu değilse editörden yükle
    if (!sdkint::IsInstalled()) {
        std::string ierr;
        int n = sdkint::InstallFromEditor(&ierr);
        if (!sdkint::IsInstalled()) {
            if (err) *err = "ImGui SDK kurulamadi (" + (ierr.empty() ? "imgui_sdk zip el ile cikartin" : ierr) + ")";
            return false;
        }
        (void)n;
    }

    // 4) üretim ayarları → codegen
    codegen::g_settings.projectName = name;
    codegen::g_settings.backend  = p.backend;
    codegen::g_settings.themeId  = p.themeId;
    codegen::g_settings.genVS2019 = true;
    codegen::g_settings.useSdk   = true;                    // SDK referans modu (v7)
    codegen::g_settings.vsYear   = p.vsYear > 0 ? p.vsYear : 2019;
    codegen::g_settings.sdkRoot  = sdkint::SdkRoot();

    if (!codegen::EmitProject(folder)) {
        if (err) *err = "cozum uretilemedi: " + folder;
        return false;
    }

    // 5) geçmişe yaz
    ProjectEntry e;
    e.name = name;
    e.dir = projDir;
    e.sln = JoinPathA(folder, name + ".sln");
    e.created = NowStr();
    e.lastOpened = "-";
    e.vsYear = codegen::g_settings.vsYear;
    e.backend = p.backend;
    e.themeId = p.themeId;
    // aynı klasör yeniden üretilmişse eski kaydı tazele (çift satır olmasın)
    for (size_t i = 0; i < History().size(); i++) {
        if (s_hist[i].dir == e.dir) { s_hist.erase(s_hist.begin() + i); break; }
    }
    s_hist.insert(s_hist.begin(), e);          // en yeni başta
    SaveHistory();
    SetActive(0);                               // v7.1: yeni proje = AKTİF (senkron hedefi)

    // 6) hemen VS'de aç ("buttona tıkladığımda VS2019 açılsın" akışı)
    if (p.openAfter) {
        std::string lerr;
        if (!OpenInVS(e, &lerr)) {
            // açılamadıysa da proje üretilmiştir — bilgi olarak taşı, hata değil
            if (err) *err = "";                 // üretim başarılı: hatayı temizle
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
//  eylemler
bool OpenInVS(ProjectEntry& e, std::string* err) {
    if (err) err->clear();
    if (!FileExistsA(e.sln)) {
        // sln kaybolduysa proje klasöründe ara
        std::string cand = JoinPathA(e.dir, BaseNameA(e.sln));
        if (FileExistsA(cand)) e.sln = cand;
        else {
            if (err) *err = "cozum yok: " + e.sln;
            return false;
        }
    }
    std::string used, lerr;
    bool ok = vsint::LaunchSolutionInVS(e.sln, e.vsYear, &used, &lerr);
    if (ok) {
        e.lastOpened = NowStr();
        SaveHistory();
    } else if (err) *err = lerr;
    return ok;
}

bool OpenFolder(const ProjectEntry& e) {
    if (!FileExistsA(e.dir)) return false;
#ifdef _WIN32
    std::wstring w = Utf8ToWideStr(e.dir);
    HINSTANCE h = ShellExecuteW(nullptr, L"open", L"explorer.exe", w.c_str(), nullptr, SW_SHOWNORMAL);
    return (INT_PTR)h > 32;
#else
    return system((std::string("xdg-open \"") + e.dir + "\" >/dev/null 2>&1").c_str()) == 0;
#endif
}

bool LoadDesign(const ProjectEntry& e) {
    std::string info = JoinPathA(e.dir, "Forms.info");
    if (!FileExistsA(info)) return false;
    bool ok = forms::LoadProject(info);
    if (ok) SetActiveByDir(e.dir);              // v7.1: tasarım yüklendi → proje aktif
    return ok;
}

bool UpdateProject(ProjectEntry& e, std::string* err) {
    if (err) err->clear();
    if (!FileExistsA(JoinPathA(e.dir, e.name + ".vcxproj"))) {
        if (err) *err = "proje klasoru yok: " + e.dir;
        return false;
    }
    if (!sdkint::IsInstalled()) {
        std::string ierr;
        sdkint::InstallFromEditor(&ierr);
        if (!sdkint::IsInstalled()) {
            if (err) *err = "ImGui SDK yok (" + ierr + ")";
            return false;
        }
    }
    // üretim ayarları — projenin kayıtlı kimliğiyle
    codegen::g_settings.projectName = e.name;
    codegen::g_settings.backend  = e.backend;
    codegen::g_settings.themeId  = e.themeId;
    codegen::g_settings.genVS2019 = true;
    codegen::g_settings.useSdk   = true;
    codegen::g_settings.vsYear   = e.vsYear > 0 ? e.vsYear : 2019;
    codegen::g_settings.sdkRoot  = sdkint::SdkRoot();
    std::string folder = DirOfA(e.sln);
    if (folder.empty() || !FileExistsA(folder)) folder = DirOfA(e.dir);
    if (!codegen::EmitProject(folder)) {
        if (err) *err = "yeniden uretilemedi: " + folder;
        return false;
    }
    return true;
}

} // namespace projmgr
