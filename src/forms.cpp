// forms.cpp — çok formlu proje katmanı
#include "forms.h"
#include <sstream>

namespace forms {

static std::vector<FormEntry> g_forms;
static int g_active = 0;
static std::string g_projectDir;

// v7.5 — açılış formu + "Panel: VAR/YOK" üretim modu (Forms.info'da saklanır)
//   PanelApp == true  → "Panel: VAR" : formlar 'IMOD — Uygulama' KONAK penceresi
//                                içinde YÜZEN ImGui pencereleridir (klasik mod)
//   PanelApp == false → "Panel: YOK" : çerçeve YOK — form KENDİ çerçevesiz
//                                penceresiyle masaüstünde açılır (ImGui başlık
//                                çubuğu = pencere; tasarım boyutunda, sürüklenir)
// (v7.4'te anlam TERSDİ — v7.5'te kullanıcı istediği gibi düzeltildi; eski
//  "PanelApp" anahtarı yüklenirken terslenir → proje modu değişmez)
static std::string g_startupForm;          // "" = listedeki ilk form
static bool g_panelApp = true;             // varsayılan: Panel: VAR (konak pencere)
static bool g_projectDll = false;          // v7.7: varsayılan Proje: EXE (DLL = enjeksiyon modu)
static bool g_panelScene = false;         // v8.0: "Panel: SCENE" (DLL: formlar oyunun sahnesinde)

std::string StartupForm() { return g_startupForm; }
void SetStartupForm(const std::string& name) {
    // yalnız VAROLAN forma işaretlenebilir; boş = ilk form
    if (name.empty()) { g_startupForm = ""; return; }
    for (auto& f : g_forms) if (f.name == name) { g_startupForm = name; return; }
}
int StartupIndex() {
    if (!g_startupForm.empty())
        for (size_t i = 0; i < g_forms.size(); i++)
            if (g_forms[i].name == g_startupForm) return (int)i;
    return 0;                               // varsayılan: ilk form
}
bool PanelApp() { return g_panelApp; }
void SetPanelApp(bool on) { g_panelApp = on; }
bool ProjectDll() { return g_projectDll; }                    // v7.7
void SetProjectDll(bool on) { g_projectDll = on; }
bool PanelScene() { return g_panelScene; }                    // v8.0
void SetPanelScene(bool on) { g_panelScene = on; }

// v7.5: panel modunu oku — yeni anahtar "PanelVar" (1 = Panel: VAR / konak).
// Eski v7.4 dosyalarındaki "PanelApp" anlamı TERSDİ (1 = form kendi penceresinde)
// → göçte TERSLENİR ki mevcut projenin pencere modu DEĞİŞMESİN.
// İkisi de yoksa varsayılan: Panel: VAR (konak pencere).
static bool ReadPanelMode(const json::Value& root) {
    if (root.Has(L"PanelVar")) return root.Get(L"PanelVar").AsNum(1) != 0;
    if (root.Has(L"PanelApp")) return root.Get(L"PanelApp").AsNum(0) == 0;
    return true;
}

// ---------------------------------------------------------------------------
//  g_model ↔ aktif form senkronizasyonu (özgün M2God park/unpark mekanizması)
//  Editör yüzeyi HER ZAMAN g_model'i düzenler; form değişince:
//    park  : g_model → aktif form girdisine (derin kopya, JSON üzerinden güvenli)
//    unpark: aktif form girdisi → g_model
// ---------------------------------------------------------------------------
void ParkActiveToModel() {
    FormEntry* f = Active();
    if (!f) return;
    json::Value v = g_model.ToJson();
    int keepW = f->model.formW, keepH = f->model.formH;
    f->model.ClearAll();
    f->model.FromJson(v);
    f->model.formW = g_model.formW;
    f->model.formH = g_model.formH;
    f->model.formProps = g_model.formProps;
    f->model.formEvents = g_model.formEvents;
    if (f->model.formW <= 0) f->model.formW = keepW;
    if (f->model.formH <= 0) f->model.formH = keepH;
}
void SyncModelFromActive() {
    FormEntry* f = Active();
    if (!f) return;
    json::Value v = f->model.ToJson();
    g_model.ClearAll();
    g_model.FromJson(v);
    g_model.formW = f->model.formW;
    g_model.formH = f->model.formH;
    g_model.formProps = f->model.formProps;
    g_model.formEvents = f->model.formEvents;
    g_model.SelectForm();
}

void Init() {
    g_forms.clear();
    FormEntry f;
    f.name = "Form1";
    f.parked = false;
    f.model.formW = 430; f.model.formH = 460;
    f.model.formProps["Name"] = "Form1";
    f.model.formProps["Text"] = "Form1";
    f.model.formProps["ClientSize"] = "430, 460";
    g_forms.push_back(std::move(f));
    g_active = 0;
    g_projectDir = "";
    g_startupForm = "";                     // v7.4: yeni proje → ilk form açılır
    g_panelApp = true;                      // v7.5: yeni proje → Panel: VAR (konak pencere)
    g_projectDll = false;                   // v7.7: yeni proje → Proje: EXE
    g_panelScene = false;                   // v8.0: yeni proje → SCENE kapalı
    SyncModelFromActive();
}
size_t Count() { return g_forms.size(); }
int ActiveIndex() { return g_active; }
FormEntry* Active() { return g_active >= 0 && g_active < (int)g_forms.size() ? &g_forms[g_active] : nullptr; }
FormEntry* At(size_t i) { return i < g_forms.size() ? &g_forms[i] : nullptr; }
std::vector<FormEntry>& All() { return g_forms; }

std::string NewForm(const std::string& baseName) {
    // Form2, Form3... çakışmayan ad
    int n = (int)g_forms.size() + 1;
    std::string name = baseName.empty() ? "Form" + std::to_string(n) : baseName;
    while (true) {
        bool clash = false;
        for (auto& f : g_forms) if (f.name == name) { clash = true; break; }
        if (!clash) break;
        name = "Form" + std::to_string(++n);
    }
    FormEntry f;
    f.name = name;
    f.parked = false;
    f.model.formW = 430; f.model.formH = 460;
    f.model.formProps["Name"] = name;
    f.model.formProps["Text"] = name;
    f.model.formProps["ClientSize"] = "430, 460";
    // diğerlerini park et
    ParkActiveToModel();
    for (auto& ff : g_forms) ff.parked = true;
    g_forms.push_back(std::move(f));
    g_active = (int)g_forms.size() - 1;
    SyncModelFromActive();
    g_modelDirty = true;
    return name;
}
void RenameActive(const std::string& newName) {
    FormEntry* f = Active();
    if (!f || newName.empty()) return;
    for (auto& ff : g_forms) if (ff.name == newName && &ff != f) return;  // çakışma
    if (!g_startupForm.empty() && g_startupForm == f->name)
        g_startupForm = newName;            // v7.4: açılış formu yeniden adlandı → işaret takip eder
    f->name = newName;
    f->model.formProps["Name"] = newName;
    g_model.formProps["Name"] = newName;
    if (g_model.formProps.count("Text") && g_model.formProps["Text"] == "")
        g_model.formProps["Text"] = newName;
    if (f->model.formProps.count("Text") && f->model.formProps["Text"] == "")
        f->model.formProps["Text"] = newName;
    g_modelDirty = true;
}
bool DeleteAt(int index) {
    if (g_forms.size() <= 1) return false;    // son form silinemez
    if (index < 0 || index >= (int)g_forms.size()) return false;
    ParkActiveToModel();
    // v7.4: silinen form açılış formuydu → ilk forma dön
    if (!g_startupForm.empty() && g_startupForm == g_forms[index].name) g_startupForm = "";
    g_forms.erase(g_forms.begin() + index);
    if (g_active >= (int)g_forms.size()) g_active = (int)g_forms.size() - 1;
    if (g_active >= 0) g_forms[g_active].parked = false;
    SyncModelFromActive();
    g_modelDirty = true;
    return true;
}
void SwitchTo(int index) {
    if (index < 0 || index >= (int)g_forms.size()) return;
    g_forms[index].viewClosed = false;   // v7.6: listeden tıklandı → yüzeyde YENİDEN AÇ
    if (index == g_active) return;
    ParkActiveToModel();
    for (size_t i = 0; i < g_forms.size(); i++) g_forms[i].parked = ((int)i != index);
    g_active = index;
    g_forms[index].parked = false;
    SyncModelFromActive();
}
bool ViewClosed(int index) {
    if (index < 0 || index >= (int)g_forms.size()) return false;
    return g_forms[index].viewClosed;
}
void SetViewClosed(int index, bool closed) {
    if (index < 0 || index >= (int)g_forms.size()) return;
    g_forms[index].viewClosed = closed;
}

std::string ProjectDir() { return g_projectDir; }
void SetProjectDir(const std::string& d) { g_projectDir = d; }

// --- tek dosya kayıt -------------------------------------------------------
// v7.2: saf yazım çekirdeği — ProjectDir'e bağlanmaz. g_modelDirty'yi TEMİZLER
// (kayıt semantics — SaveProjectAs ile aynı; oturum kaydı da "kaydedildi" der).
// DİKKAT: ParkActiveToModel → FromJson ara adımda dirty=true yapar; sonda
// bilinçli olarak temizlenir (kök neden: FromJson'un global yan etkisi).
bool SaveProjectTo(const std::string& path) {
    ParkActiveToModel();   // g_model → aktif form girdisi
    json::Value root = json::Value::MakeObj();
    SetS(root, "format", "imgod-project");
    root.Set("version", (double)4);
    root.Set("FormCount", (double)g_forms.size());
    root.Set("Active", (double)g_active);
    json::Value arr = json::Value::MakeArr();
    for (auto& f : g_forms) {
        json::Value fv = f.model.ToJson();
        fv.Set("FormName", f.name);
        arr.Push(fv);
    }
    root.Set("Forms", arr);
    // v7.4: açılış formu + panel modu da tek dosyada taşınır
    SetS(root, "Startup", g_startupForm.empty() ? (g_forms.empty() ? "" : g_forms[0].name) : g_startupForm);
    root.Set("PanelVar", g_panelApp ? 1.0 : 0.0);   // v7.5: VAR=1 (konak)
    root.Set("PanelScene", g_panelScene ? 1.0 : 0.0);   // v8.0: 1 = Panel: SCENE
    root.Set("ProjectDll", g_projectDll ? 1.0 : 0.0);   // v7.7: 1 = DLL üretimi
    bool ok = WriteFileTextA(path, json::Stringify(root, true) + "\n");
    if (ok) g_modelDirty = false;   // kaydedildi → temiz (ProjectDir DOKUNULMAZ)
    return ok;
}
bool SaveProjectAs(const std::string& path) {
    if (!SaveProjectTo(path)) return false;
    SetProjectDir(DirOfA(path));
    g_modelDirty = false;
    return true;
}

bool LoadProject(const std::string& path) {
    std::string txt;
    if (!ReadFileTextA(path, txt)) return false;
    bool ok = false;
    json::Value root = json::Parse(txt, &ok);
    if (!ok || !root.IsObj()) return false;
    // klasör projesi mi? (Forms.info)
    if (BaseNameA(path) == "Forms.info") {
        SetProjectDir(DirOfA(path));
        return LoadFolderProject(path);
    }
    const json::Value& arr = root.Get(L"Forms");
    if (arr.t != json::Value::ARR) {
        // belki tek-form .imgod (model.ToJson) — doğrudan yükle
        g_forms.clear();
        FormEntry f; f.name = "Form1"; f.parked = false;
        if (f.model.FromJson(root)) { g_forms.push_back(std::move(f)); g_active = 0; SyncModelFromActive(); return true; }
        return false;
    }
    g_forms.clear();
    for (auto& fv : arr.arr) {
        FormEntry f;
        f.name = WideStrToUtf8(fv.Get(L"FormName").AsStr(L"Form1"));
        if (f.name.empty()) f.name = "Form" + std::to_string(g_forms.size() + 1);
        f.model.FromJson(fv);
        f.parked = true;
        g_forms.push_back(std::move(f));
    }
    if (g_forms.empty()) { Init(); return false; }
    g_active = (int)root.Get(L"Active").AsNum(0);
    if (g_active < 0 || g_active >= (int)g_forms.size()) g_active = 0;
    g_forms[g_active].parked = false;
    // v7.4: açılış formu + panel modu (eski dosyada yoksa varsayılan)
    g_startupForm = WideStrToUtf8(root.Get(L"Startup").AsStr(L""));
    g_panelApp = ReadPanelMode(root);   // v7.5: PanelVar + eski PanelApp göçü
    g_projectDll = root.Get(L"ProjectDll").AsNum(0) != 0;   // v7.7 (eski dosyada yok → EXE)
    g_panelScene = root.Has(L"PanelScene") && root.Get(L"PanelScene").AsNum(0) != 0;   // v8.0 (eski dosyada yok → kapalı)
    SyncModelFromActive();
    SetProjectDir(DirOfA(path));
    g_modelDirty = false;
    return true;
}

// --- klasör projesi (Forms.info + FormN.info) -------------------------------
bool SaveFolderProject(const std::string& dir) {
    ParkActiveToModel();   // g_model → aktif form girdisi
    if (!MkDirsA(dir)) return false;
    std::string infoPath = JoinPathA(dir, "Forms.info");
    json::Value root = json::Value::MakeObj();
    SetS(root, "format", "imgod-folder");
    root.Set("FormCount", (double)g_forms.size());
    root.Set("Active", (double)g_active);
    json::Value names = json::Value::MakeArr();
    for (auto& f : g_forms) names.Push(json::Value::MakeStr(Utf8ToWideStr(f.name)));
    root.Set("Names", names);
    // v7.4: açılış formu + "Panel: VAR/YOK" üretim modu — Forms.info'da kalıcı
    SetS(root, "Startup", g_startupForm.empty() ? (g_forms.empty() ? "" : g_forms[0].name) : g_startupForm);
    root.Set("PanelVar", g_panelApp ? 1.0 : 0.0);   // v7.5: VAR=1 (konak)
    root.Set("PanelScene", g_panelScene ? 1.0 : 0.0);   // v8.0: 1 = Panel: SCENE
    root.Set("ProjectDll", g_projectDll ? 1.0 : 0.0);   // v7.7: 1 = DLL üretimi
    // proje genelinde aktif renderer/backend tercihini de sakla
    if (!WriteFileTextA(infoPath, json::Stringify(root, true) + "\n")) return false;
    for (auto& f : g_forms) {
        std::string fp = JoinPathA(dir, f.name + ".info");
        if (!f.model.Save(fp)) return false;
    }
    SetProjectDir(dir);
    g_modelDirty = false;
    return true;
}
bool LoadFolderProject(const std::string& infoPath) {
    std::string txt;
    if (!ReadFileTextA(infoPath, txt)) return false;
    bool ok = false;
    json::Value root = json::Parse(txt, &ok);
    if (!ok || !root.IsObj()) return false;
    std::string dir = DirOfA(infoPath);
    const json::Value& names = root.Get(L"Names");
    g_forms.clear();
    if (names.t == json::Value::ARR) {
        for (auto& nv : names.arr) {
            FormEntry f;
            f.name = WideStrToUtf8(nv.AsStr());
            if (f.name.empty()) continue;
            std::string fp = JoinPathA(dir, f.name + ".info");
            f.model.Load(fp);
            f.parked = true;
            g_forms.push_back(std::move(f));
        }
    }
    if (g_forms.empty()) { Init(); return false; }
    g_active = (int)root.Get(L"Active").AsNum(0);
    if (g_active < 0 || g_active >= (int)g_forms.size()) g_active = 0;
    g_forms[g_active].parked = false;
    // v7.4: açılış formu + panel modu (eski klasörlerde yok → varsayılan)
    g_startupForm = WideStrToUtf8(root.Get(L"Startup").AsStr(L""));
    g_panelApp = ReadPanelMode(root);   // v7.5: PanelVar + eski PanelApp göçü
    g_projectDll = root.Get(L"ProjectDll").AsNum(0) != 0;   // v7.7 (eski klasörde yok → EXE)
    g_panelScene = root.Has(L"PanelScene") && root.Get(L"PanelScene").AsNum(0) != 0;   // v8.0 (eski klasörde yok → kapalı)
    if (!g_startupForm.empty() && StartupIndex() == 0) {
        bool found = false;
        for (auto& f : g_forms) if (f.name == g_startupForm) { found = true; break; }
        if (!found) g_startupForm = "";      // eski isim yok → ilk form
    }
    SyncModelFromActive();
    SetProjectDir(dir);
    g_modelDirty = false;
    return true;
}

// --- kod gezgini ------------------------------------------------------------
std::vector<Ctrl*> ObjectsOf(int formIndex) {
    std::vector<Ctrl*> out;
    if (formIndex < 0 || formIndex >= (int)g_forms.size()) return out;
    for (Ctrl* c : g_forms[formIndex].model.ctrls) out.push_back(c);
    return out;
}
std::vector<std::pair<std::string, std::string>> FormEventsOf(int formIndex) {
    std::vector<std::pair<std::string, std::string>> out;
    if (formIndex < 0 || formIndex >= (int)g_forms.size()) return out;
    for (auto& kv : g_forms[formIndex].model.formEvents) out.push_back(kv);
    return out;
}

} // namespace forms
