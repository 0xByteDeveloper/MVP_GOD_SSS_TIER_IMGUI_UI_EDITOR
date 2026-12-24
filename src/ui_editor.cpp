// ============================================================================
//  ui_editor.cpp — IMGUI_GOD_SSSTIER editör kabuğu.
//  * Başlangıç ekranı: VS seç & bağlan | önceki tasarımı aç | VS'siz devam + motor bilgisi
//  * Ana kabuk: menü çubuğu + araç çubuğu + 4 panel (Kod Gezgini, Araç Kutusu,
//    Formlar, Özellikler/Olaylar) + canvas + durum çubuğu + sürüklenebilir ayraçlar
//  * Üretim diyaloğu: D3D sürümü seçimi (dx9/dx10/dx11/dx12/opengl3) + tema + hedef
// ============================================================================
#include "ui_editor.h"
#include "model.h"
#include "forms.h"
#include "catalog.h"
#include "theme.h"
#include "vsint.h"
#include "codegen.h"
#include "sdkint.h"
#include "projmgr.h"
#include "buildint.h"     // v8.2: Derleme Merkezi (MSBuild + kuyruk)
#include "canvas.h"
#include <windows.h>
#include <commdlg.h>
#include "imgui_internal.h"
#include <cstdio>
#include <sstream>

namespace ui_editor {

bool g_showToolbox = true, g_showCodetree = true, g_showForms = true, g_showProps = true;

static std::string s_status = "HAZIR";
static std::string s_selftestPath;
static std::string s_pendingOpen;
static bool s_genDialog = false;             // üretim diyaloğu açık
static bool s_aboutOpen = false;
static bool s_newProjOpen = false;      // v7: yeni proje diyaloğu (menüden, editörde)
static bool s_projectsOpen = false;     // v7: "Projelerim" geçmiş diyaloğu
// ---- v8.2: DERLEME MERKEZİ (Derle/Toplu/Mega — MSBuild) ----
static bool s_buildOpen = false;        // Derleme Merkezi penceresi açık mı
static int  s_buildBit = 0;             // 0 = x64, 1 = x86 (32-bit)
static int  s_buildCfg = 0;             // 0 = Release, 1 = Debug
static int  s_buildRestoreBackend = -1; // mega derleme: kullanıcının DX'i (bitince geri)
static bool s_buildWasRunning = false;  // kuyruk bitişini yakalamak için
static std::string s_buildInfo;         // panel bilgi satırı (son eylem özeti)
static int s_editorTheme = theme::TImGuiDark;
static bool s_renameInit = false;      // form adlandırma popup'ı tampon bayrağı
static bool s_popupAtFrameStart = false; // kare başında popup açık mıydı (ESC yarışı için)

// ---- v8.3: DİYALOG Z-SIRASI ----
// KULLANICI HATASI: "derleme merkezi imgui editordeki formun arkasında kalıyor
// tıklanmıyor". KÖK NEDEN: canvas her karede TASARIM FORMUNU ImGui görüntü
// yığınının en önüne taşıyordu (BringWindowToDisplayFront). Diyalog pencereleri
// (Derleme Merkezi, Kod Üret, Projelerim...) daha önceki karelerde oluşturulduğu
// için g.Windows dizisinde formun ARKASINDA kalıyordu → form diyaloğun üstüne
// çizilir ve (ImGui hit-test önden-arkaya yapıldığı için) fare tıklamalarını
// diyaloğun ELİNDEN ÇALIYORDU. Çözüm iki katmanlı:
//   1) canvas: diyalog açıkken formu öne taşımayı askıya alır (AnyDialogOpen)
//   2) ui_editor: kare sonunda AÇIK DİYALOĞU her durumda en öne geri taşır
//      (kullanıcı forma tıklayıp odayı forma verse bile panel kaçmaz)
// Pencere adları tek yerden — FindWindowByName aramalarıyla birebir eşleşsin.
static const char* const kDlgBuild    = "Derleme Merkezi (v8.4)";
static const char* const kDlgGen      = "Kod \303\234ret — Ayarlar";
static const char* const kDlgNewProj  = "Yeni Proje Olustur (VS2019 C++)";
static const char* const kDlgProjects = "Projelerim — Gecmis";
static const char* const kDlgAbout    = "Hakk\304\261nda";
// v8.3: paneldeki x64 radyo düğmesinin son çizim dikdörtgeni (buildclick testi —
// x64 radyosu tasarım formunun KAPLADIĞI bölgededir: gerçek fare mesajı
// panelin bu düğmesine gönderilir; tıklamanın panele ULAŞTIĞI s_buildBit
// değişimiyle kanıtlanır — z-sırası bozukken form bu tıkı yutardı)
static ImVec2 s_x64RadioMin(-1, -1), s_x64RadioMax(-1, -1);

bool AnyDialogOpen() {
    return s_buildOpen || s_genDialog || s_newProjOpen || s_projectsOpen || s_aboutOpen;
}

// ---- diyaloglar (comdlg — Wine altında da çalışır) ----
std::string OpenDlg(const char* title, const char* filter, const std::string& initialDir) {
    char file[MAX_PATH] = "";
    OPENFILENAMEA ofn = { sizeof(ofn) };
    ofn.hwndOwner = GetActiveWindow();
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = title;
    ofn.lpstrFilter = filter;
    // v7.2: başlangıç klasörü — "Documents'ta açılacak dosya yok" şikayeti
    if (!initialDir.empty() && FileExistsA(initialDir)) ofn.lpstrInitialDir = initialDir.c_str();
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_EXPLORER | OFN_NOCHANGEDIR;
    if (GetOpenFileNameA(&ofn)) return file;
    return "";
}
std::string SaveDlg(const char* title, const char* filter, const char* defExt) {
    char file[MAX_PATH] = "";
    OPENFILENAMEA ofn = { sizeof(ofn) };
    ofn.hwndOwner = GetActiveWindow();
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = title;
    ofn.lpstrFilter = filter;
    ofn.lpstrDefExt = defExt;
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_EXPLORER | OFN_NOCHANGEDIR;
    if (GetSaveFileNameA(&ofn)) return file;
    return "";
}
void StatusUpdate(const std::string& s) { s_status = s; }
void SetSelftest(const std::string& p) { s_selftestPath = p; }
void SetPendingOpen(const std::string& p) { s_pendingOpen = p; }

bool ToolbarButton(const char* label, const char* desc, bool enabled) {
    ImGui::BeginDisabled(!enabled);
    bool c = ImGui::SmallButton(label);
    if (ImGui::IsItemHovered()) { ImGui::SetTooltip("%s", desc); StatusUpdate(desc); }
    ImGui::EndDisabled();
    return c;
}
// 6. TUR (gizli hata tespiti): eski araç çubuğu `SameLine()+Separator()`
// kullanıyordu — Separator YATAY satır sonlandırıcıdır → düğmeler satırlara
// SARIP 30px'lik araç çubuğundan taşıp kılıyordu (Geri'den sonrası görünmez).
// Artık dikey çizgi draw-list ile çizilir + Dummy yer tutar → satır AKICI kalır.
static void ToolbarSep() {
    ImGui::SameLine();
    ImVec2 a = ImGui::GetCursorScreenPos();
    float h = ImGui::GetTextLineHeight();
    ImGui::GetWindowDrawList()->AddLine(ImVec2(a.x + 4, a.y + 2), ImVec2(a.x + 4, a.y + h - 1),
                                        ImGui::GetColorU32(ImGuiCol_Separator), 1.0f);
    ImGui::Dummy(ImVec2(10, 1));   // ayracın yerini tut (satırı bozmaz)
    ImGui::SameLine();
}

// ---------------------------------------------------------------------------
//  başlangıç ekranı — ÖNCE VS seçimi, sonra sıfır form (özgün akış)
struct WelcomeState {
    std::vector<vsint::VSInstance> insts;
    int sel = 0;
    bool scanned = false;
    bool connectFailed = false;
    std::string connectMsg;
    int editorBackendView = (int)EditorBackend::DX11;
    // v7.2: çözümde birden çok .vcxproj varsa proje seçim listesi (Faz 2.30
    // "Proje Seç" diyaloğunun ImGui karşılığı)
    std::string pickSln;                       // bekleyen çözüm yolu
    std::vector<std::string> pickProjects;     // aday .vcxproj yolları
    int pickSel = 0;
};
static WelcomeState s_w;

// ---------------------------------------------------------------------------
//  v7 — Yeni Proje formu (welcome + menü diyaloğı ORTAK gövde)
//  "M2GodWin32 Faz 2.30'daki gibi": isim gir (VS isterse seç) → VS2019 C++
//  çözümü doğar → düğme tıklamasıyla VS2019 açılır.
struct NewProjState {
    char name[128] = "";
    char folder[512] = "";
    int  vsSel = 0;             // 0=VS2019 1=VS2022 2=VS2017 3=Seçme(otomatik)
    int  backend = (int)EditorBackend::DX11;
    int  theme = 0;
    bool openAfter = true;
    bool folderInit = false;
    std::string msg;
    int msgOk = 0;              // 0=hata 1=bilgi
    int sdkRefresh = 0;         // SDK durum sayacı (kur sonrası tazele)
};
static NewProjState s_np;

static int VsYearOfSel(int sel) {
    switch (sel) { case 1: return 2022; case 2: return 2017; case 3: return 0; default: return 2019; }
}

// oluşturma eylemi — hem welcome hem diyaloğundan çağrılır
static void DoCreateProject(EditorState* es) {
    projmgr::CreateParams p;
    p.name = s_np.name;
    p.folder = s_np.folder;
    p.vsYear = VsYearOfSel(s_np.vsSel);
    p.backend = s_np.backend;
    p.themeId = s_np.theme;
    p.openAfter = s_np.openAfter;
    std::string err;
    if (projmgr::CreateProject(p, &err)) {
        std::string nm = projmgr::SanitizeName(p.name);
        s_np.msg = "OLUSTURULDU: " + nm + " — " + JoinPathA(p.folder, nm);
        s_np.msgOk = 1;
        s_status = "Proje olusturuldu: " + nm + (p.openAfter ? " (VS aciliyor...)" : "");
        s_np.sdkRefresh++;
        if (es) es->welcome = 0;             // editöre geç — tasarım burada devam
    } else {
        s_np.msg = err.empty() ? "Olusturulamadi" : ("HATA: " + err);
        s_np.msgOk = 0;
        if (err.empty()) s_np.msg += " (proje uretildi ama VS acilamadi — Projelerim'den tekrar deneyin)";
    }
}

// ortak form gövdesi. inWelcome=true → başlıklar/kaydırmalar welcome'a uyar
static void DrawNewProjectForm(EditorState* es, bool inWelcome) {
    if (!s_np.folderInit) {
        snprintf(s_np.folder, sizeof s_np.folder, "%s", projmgr::DefaultLocation().c_str());
        s_np.folderInit = true;
    }
    ImGui::TextUnformatted("Proje Adi:");
    ImGui::SetNextItemWidth(-1);
    ImGui::InputText("##npname", s_np.name, sizeof s_np.name);
    ImGui::TextUnformatted("Konum (proje klasoru buraya olusur):");
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 90);
    ImGui::InputText("##npfolder", s_np.folder, sizeof s_np.folder);
    ImGui::SameLine();
    if (ImGui::Button("Gozat...##npb")) {
        std::string p = SaveDlg("Hedef klasor sec", "Klasor secimi\0\0", "");
        if (!p.empty()) { p = DirOfA(p); if (p.empty()) p = "."; snprintf(s_np.folder, sizeof s_np.folder, "%s", p.c_str()); }
    }
    // Visual Studio seçimi — İSTERSE seçer, istemezse varsayılan VS2019
    ImGui::TextUnformatted("Visual Studio (istege bagli — secmezsen VS2019 uretilir):");
    const char* vsItems[] = { "VS2019 (varsayilan — v142)", "VS2022 (v143)", "VS2017 (v141)", "Secme — otomatik (VS2019 cozumu)" };
    ImGui::SetNextItemWidth(-1);
    ImGui::Combo("##npvs", &s_np.vsSel, vsItems, IM_ARRAYSIZE(vsItems));
    // motor + tema
    {
        const char* bes[] = { "DirectX 11", "DirectX 9", "DirectX 10", "DirectX 12", "OpenGL 3" };
        const char* ths[6];
        for (auto& t : theme::List()) ths[t.id] = t.name;
        ImGui::TextUnformatted("Motor / Tema:");
        ImGui::SetNextItemWidth(-95);
        ImGui::Combo("##npbe", &s_np.backend, bes, IM_ARRAYSIZE(bes));
        ImGui::SameLine();
        ImGui::SetNextItemWidth(90);
        ImGui::Combo("##npth", &s_np.theme, ths, 6);
    }
    ImGui::Checkbox("Uretince Visual Studio'da ac", &s_np.openAfter);
    // SDK durumu
    {
        std::string st = sdkint::StatusText();
        bool ok = sdkint::IsInstalled();
        ImGui::PushStyleColor(ImGuiCol_Text, ok ? IM_COL32(120, 220, 140, 255) : IM_COL32(240, 160, 90, 255));
        ImGui::TextWrapped("ImGui SDK: %s  [%s]", st.c_str(), sdkint::SdkRoot().c_str());
        ImGui::PopStyleColor();
        if (!ok) {
            ImGui::SameLine();
            if (ImGui::Button("SDK'yi Kur (editorden)")) {
                std::string e;
                int n = sdkint::InstallFromEditor(&e);
                s_np.sdkRefresh++;
                s_np.msg = n >= 0 ? ("SDK kuruldu: " + std::to_string(n) + " dosya") : ("SDK kurulamadi: " + e);
                s_np.msgOk = n >= 0 ? 1 : 0;
            }
        } else {
            ImGui::SameLine();
            if (ImGui::Button("SDK Klasoru##np")) sdkint::OpenSdkFolder();
        }
    }
    if (!s_np.msg.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, s_np.msgOk ? IM_COL32(120, 220, 140, 255) : IM_COL32(245, 120, 90, 255));
        ImGui::TextWrapped("%s", s_np.msg.c_str());
        ImGui::PopStyleColor();
    }
    // BÜYÜK düğme — "buttona tıkladığımda VS2019 açılsın"
    {
        bool valid = projmgr::IsValidName(s_np.name);
        ImGui::BeginDisabled(!valid);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.42f, 0.22f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.55f, 0.28f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.24f, 0.62f, 0.33f, 1.0f));
        if (ImGui::Button("PROJEYI OLUSTUR — VS2019 C++ cozumu (.sln + .vcxproj)", ImVec2(-1, 40)))
            DoCreateProject(es);
        ImGui::PopStyleColor(3);
        ImGui::EndDisabled();
        if (!valid && s_np.name[0])
            ImGui::TextDisabled("Gecerli bir isim girin: harf ile baslar, bos degil (orn: DenemImgui)");
    }
    (void)inWelcome;
}

// dosya aç diyalogu için akıllı başlangıç klasörü (v7.2):
// aktif proje → son proje → son kayıt klasörü → Documents
static std::string SmartOpenDir() {
    std::string d = projmgr::ActiveDir();
    if (d.empty() && !projmgr::History().empty()) d = projmgr::History()[0].dir;
    if (d.empty()) d = forms::ProjectDir();
    if (d.empty() || !FileExistsA(d)) d = projmgr::DefaultLocation();
    return d;
}

// ---------------------------------------------------------------------------
//  v7 — Projelerim tablosu (welcome + diyaloğunda ortak)
static void DrawProjectsTable(EditorState* es) {
    auto& hist = projmgr::History();
    projmgr::RemoveMissing();
    if (hist.empty()) {
        ImGui::TextDisabled("(henuz proje uretilmedi — ustteki formdan ilk projenizi olusturun)");
        return;
    }
    static ImGuiTableFlags tf = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
                                ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingFixedFit;
    float actW = ImGui::GetContentRegionAvail().x;
    // v7.2 DÜZELTME: Eylemler sütunu ESKİDEN stretch'te %17'ye sıkışıyordu →
    // "VS'de Ac"den sonraki düğmeler PENCERE DIŞINA kırpılıyordu (kullanıcı
    // "düğmeler çalışmıyor" derken bir kısmını GÖREMİYORDU). Sütunlar
    // yeniden dengelendi: Eylemler ~%35 — 5 düğme rahat sığar.
    if (ImGui::BeginTable("##projhist", 7, tf, ImVec2(0.0f, ImGui::GetTextLineHeightWithSpacing() * 9 + 8))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Ad", ImGuiTableColumnFlags_WidthFixed, actW * 0.13f);
        ImGui::TableSetupColumn("Olusturulma", ImGuiTableColumnFlags_WidthFixed, actW * 0.11f);
        ImGui::TableSetupColumn("Son Acilis", ImGuiTableColumnFlags_WidthFixed, actW * 0.10f);
        ImGui::TableSetupColumn("VS", ImGuiTableColumnFlags_WidthFixed, actW * 0.04f);
        ImGui::TableSetupColumn("Motor", ImGuiTableColumnFlags_WidthFixed, actW * 0.08f);
        ImGui::TableSetupColumn("Klasor", ImGuiTableColumnFlags_WidthFixed, actW * 0.19f);
        ImGui::TableSetupColumn("Eylemler", ImGuiTableColumnFlags_WidthFixed, actW * 0.35f);
        ImGui::TableHeadersRow();
        for (size_t i = 0; i < hist.size(); i++) {
            auto& e = hist[i];
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            // v7.2 KRİTİK DÜZELTME: satır Selectable'ı AllowOverlap İLE —
            // eskiden SpanAllColumns satırı Eylemler sütunundaki düğmelerin
            // ÜSTÜNDE kalıyordu ve düğmeler İLK TIKTI YUTUYORDU (kullanıcı:
            // "hangisine basarsam basayım işlemiyo, 2 kere basınca VS açıyor"
            // — ikinci tık aslında satıra ÇİFT TIKTI). Artık düğmeler tıklanır.
            ImGui::Selectable(e.name.c_str(), false,
                ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick |
                ImGuiSelectableFlags_AllowOverlap);
            if (ImGui::IsItemHovered() && !ImGui::IsItemClicked()) StatusUpdate(e.sln);
            // v7.2: çift tık = TAM AÇILIŞ — tasarım YÜKLENİR + VS açılır + editöre geç
            // (eskiden yalnız VS açılıyordu: "editör UI'a geçmiyor, sıfır menü")
            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) {
                std::string st;
                if (projmgr::OpenProjectFull(e, &st)) {
                    s_status = st;
                    if (es) es->welcome = 0;
                } else s_status = "Acilamadi: " + e.name;
            }
            ImGui::TableNextColumn(); ImGui::TextUnformatted(e.created.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(e.lastOpened.c_str());
            ImGui::TableNextColumn(); ImGui::Text("%s", e.vsYear ? std::to_string(e.vsYear).c_str() : "oto");
            ImGui::TableNextColumn(); ImGui::TextUnformatted(BackendNameA((EditorBackend)e.backend));
            ImGui::TableNextColumn();
            ImGui::TextWrapped("%s", e.dir.c_str());
            ImGui::TableNextColumn();
            // eylem düğmeleri — Faz 2.30 ruhu: TEK TIK → anında işlem
            if (ImGui::SmallButton((std::string("VS'de Ac##p") + std::to_string(i)).c_str())) {
                std::string err, note;
                if (projmgr::OpenInVS(e, &err, &note))
                    s_status = note.empty() ? ("VS acildi: " + e.sln)
                                            : ("VS " + note + ": " + e.sln);   // v7.7: zaten açıksa YENİ örnek açılmaz
                else { s_np.msg = "VS acilamadi: " + err; s_np.msgOk = 0; }
            }
            ImGui::SameLine();
            if (ImGui::SmallButton((std::string("Klasor##p") + std::to_string(i)).c_str()))
                projmgr::OpenFolder(e);
            ImGui::SameLine();
            if (ImGui::SmallButton((std::string("Tasarim##p") + std::to_string(i)).c_str())) {
                // v7.2: Forms.info YOKSA bile açılır (boş Form1 + proje aktif —
                // eski v7.0 projeleri ilk değişiklikte Forms.info kazanır)
                std::string note; bool had = false;
                if (projmgr::LoadDesign(e, &note, &had)) {
                    s_status = (had ? "Tasarim yuklendi: " : "Acildi: ") + e.name + " — " + note;
                    if (es) es->welcome = 0;
                } else s_status = "Tasarim yuklenemedi: " + e.name;
            }
            ImGui::SameLine();
            if (ImGui::SmallButton((std::string("Yaz##p") + std::to_string(i)).c_str())) {
                std::string err;
                if (projmgr::UpdateProject(e, &err)) s_status = "Tasarim projeye yazildi: " + e.name;
                else { s_np.msg = "Yazilamadi: " + err; s_np.msgOk = 0; }
            }
            ImGui::SameLine();
            if (ImGui::SmallButton((std::string("Sil##p") + std::to_string(i)).c_str())) {
                projmgr::Remove(i);
                s_status = "Gecisten silindi (diskteki proje durur)";
                break;   // iterasyon bozuldu — tablo yeniden kurulur
            }
        }
        ImGui::EndTable();
    }
}

// ---------------------------------------------------------------------------
//  v7 — bağımsız diyaloglar (editör modundan menü/araç çubuğu ile)
static void DrawNewProjectDialog(EditorState* es) {
    ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x * 0.5f - 330, ImGui::GetIO().DisplaySize.y * 0.5f - 240), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(660, 480), ImGuiCond_FirstUseEver);
    bool open = s_newProjOpen;
    if (ImGui::Begin(kDlgNewProj, &open, ImGuiWindowFlags_NoCollapse)) {
        DrawNewProjectForm(es, false);
    }
    ImGui::End();
    s_newProjOpen = open;
}
static void DrawProjectsDialog(EditorState* es) {
    ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x * 0.5f - 560, ImGui::GetIO().DisplaySize.y * 0.5f - 280), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(1120, 560), ImGuiCond_FirstUseEver);
    bool open = s_projectsOpen;
    if (ImGui::Begin(kDlgProjects, &open, ImGuiWindowFlags_NoCollapse)) {
        ImGui::TextWrapped("UI editorunden olusturulan tum projeler (%u kayit) — satira CIFT TIK = tasarimi yukle + VS'de ac + editore gec:",
                           (unsigned)projmgr::Count());
        ImGui::Separator();
        DrawProjectsTable(es);
    }
    ImGui::End();
    s_projectsOpen = open;
}

// ---------------------------------------------------------------------------
//  v7.2 — ÇALIŞAN VS'YE BAĞLANMA AKIŞI (Faz 2.30 DoConnectContinueWithDesign
//  uyarlaması). KULLANICI ŞİKAYETİ: "çalışan VS'lara bağlan dedim, imguiDemo'yu
//  gördüm, bastığımda TEKRAR VS2019 açtı — 2 tane Visual Studio oldu".
//  Yeni akış: çalışan örneğe DOKUNMA → sln'in projesini bul → Forms.info'yu
//  YÜKLE → editöre geç (VS asla yeniden başlatılmaz).
// ---------------------------------------------------------------------------
// bağlantı tamamlandı: projeyi benimse + tasarımı yükle + editöre geç
static void FinishConnect(EditorState* es, const std::string& sln, const std::string& projDir) {
    if (!vsint::Connect(sln, projDir)) {
        s_w.connectMsg = "Baglanilamadi: " + sln;
        return;
    }
    // v7.2: proje geçmişte yoksa kabul et — aktif senkron hedefi olsun
    // ("imgui editör formu da kaydetmiyor" akışı: bağlanan proje aktiftir)
    projmgr::ProjectEntry* pe = projmgr::AdoptProject(projDir, sln);
    std::string note;
    if (pe) {
        bool had = false;
        projmgr::LoadDesign(*pe, &note, &had);   // Forms.info varsa yükle, yoksa boş
        // had=false ise LoadDesign senkron yazdı (Forms.info + kod) — note söyler
    } else note = "proje kaydi olusturulamadi";
    s_status = "VS baglandi: " + BaseNameA(sln) + " | proje: " + BaseNameA(projDir) + " | " + note;
    s_w.connectMsg.clear();
    if (es) es->welcome = 0;                     // editöre geç — tasarım yüklendi
}

// çözüm yolundan proje klasörünü çöz → FinishConnect. Çoklu proje → listeden seç.
static void ConnectFlow(EditorState* es, const std::string& sln) {
    if (sln.empty() || !FileExistsA(sln)) {
        s_w.connectMsg = "Cozum dosyasi bulunamadi: " + sln;
        return;
    }
    std::vector<std::string> projects = vsint::ProjectsOfSolution(sln);
    if (projects.size() > 1) {
        // Faz 2.30: "PID'in çözümünde bulunan projeler — listeden seç"
        s_w.pickSln = sln;
        s_w.pickProjects = projects;
        s_w.pickSel = 0;
        s_w.connectMsg = "Cozumde " + std::to_string(projects.size()) +
                         " proje var — asagidan secin.";
        return;
    }
    std::string projDir;
    if (projects.size() == 1) projDir = DirOfA(projects[0]);
    else {
        // sln parse edilemedi: yeni düzen (sln klasör içinde) veya eski düzen (alt klasör)
        std::string d = DirOfA(sln);
        std::string base = BaseNameA(sln);          // "<Ad>.sln"
        std::string nm = base.size() > 4 ? base.substr(0, base.size() - 4) : base;
        if (FileExistsA(JoinPathA(d, nm + ".vcxproj"))) projDir = d;
        else if (FileExistsA(JoinPathA(JoinPathA(d, nm), nm + ".vcxproj"))) projDir = JoinPathA(d, nm);
        else projDir = d;
    }
    FinishConnect(es, sln, projDir);
}

// ---------------------------------------------------------------------------
//  başlangıç ekranı — v7: YENİ PROJE + PROJELERİM + (eski) VS bağlan/aç akışları
static void DrawWelcome(EditorState* es, ImGuiIO& io) {
    // v7.2: pencere 840→1020 — Eylemler düğmeleri kırpılıyordu (sağ kenar)
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f - 510, io.DisplaySize.y * 0.5f - 370));
    ImGui::SetNextWindowSize(ImVec2(1020, 740));
    ImGui::Begin("IMGUI GOD SSS TIER — Baslangic", nullptr,
        ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(90, 220, 120, 255));
    ImGui::TextUnformatted("IMGUI GOD SSS TIER v7.7 — UI Editoru + VS2019 Proje Olusturucu (EXE/DLL)");
    ImGui::PopStyleColor();
    ImGui::TextUnformatted("Isim gir (isterse VS sec) → tam VS2019 C++ cozumu uretilir; ImGui SDK %APPDATA%\\imgui_sdk'den baglanir.");
    ImGui::Separator();

    // kaydırılabilir gövde
    ImGui::BeginChild("##wscroll", ImVec2(0, -34), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar ? 0 : 0);
    // ---- 1) YENİ PROJE ----
    if (ImGui::CollapsingHeader("1) YENI PROJE OLUSTUR (VS2019 C++ cozumu)", ImGuiTreeNodeFlags_DefaultOpen)) {
        DrawNewProjectForm(es, true);
        ImGui::Separator();
    }
    // ---- 2) PROJELERİM ----
    if (ImGui::CollapsingHeader("2) PROJELERIM — GECMIS (editor urettikleri)", ImGuiTreeNodeFlags_DefaultOpen)) {
        // v7.2 — "eski projeyi nasıl açıcam?" → TEK DÜĞME: en son projeyi
        // TAM aç (tasarım + VS). Formu/Form2'yi geri yükler, editöre geçer.
        if (!projmgr::History().empty()) {
            auto& last = projmgr::History()[0];
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.42f, 0.22f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.55f, 0.28f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.24f, 0.62f, 0.33f, 1.0f));
            if (ImGui::Button((std::string("SON PROJEYI AC: ") + last.name + "  (tasarimi yukle + VS'de ac)").c_str(), ImVec2(-1, 34))) {
                std::string st;
                if (projmgr::OpenProjectFull(last, &st)) { s_status = st; es->welcome = 0; }
                else s_status = "Acilamadi: " + last.name;
            }
            ImGui::PopStyleColor(3);
        }
        ImGui::TextWrapped("Satir dugmeleri TEK TIKLA calisir — VS'de Ac / Klasor / Tasarim (formu editore yukle) / Yaz (F7 senkron) / Sil. Satira CIFT TIK = tasarimi yukle + VS'de ac + editore gec.");
        DrawProjectsTable(es);
        ImGui::Separator();
    }
    // ---- 3) çalışan VS'ye bağlan (özgün Faz 2.30 akışı) ----
    if (ImGui::CollapsingHeader("3) CALISAN VISUAL STUDIO'YA BAGLAN (Faz 2.30 akisi)")) {
        if (!s_w.scanned) { s_w.insts = vsint::Enumerate(); s_w.scanned = true; }
        ImGui::TextWrapped("Baglanilan VS ZATEN ACIK oldugundan yenisi baslatilmaz; cozumun projesi bulunur, Forms.info tasarimi yuklenir ve proje AKTIF olur (otomatik senkron hedefi).");
        if (!s_w.insts.empty()) {
            const char* names[64];
            static char bufs[64][160];
            for (size_t i = 0; i < s_w.insts.size() && i < 64; i++) {
                snprintf(bufs[i], sizeof bufs[i], "PID %lu — %s", s_w.insts[i].pid, s_w.insts[i].title.c_str());
                names[i] = bufs[i];
            }
            ImGui::SetNextItemWidth(-1);
            ImGui::ListBox("##vs", &s_w.sel, names, (int)(s_w.insts.size() < 64 ? s_w.insts.size() : 64), 4);
        } else {
            ImGui::TextDisabled("(Calisan Visual Studio bulunamadi — devenv.exe)");
        }
        if (ImGui::Button("Yenile")) { s_w.insts = vsint::Enumerate(); s_w.sel = 0; }
        ImGui::SameLine();
        ImGui::BeginDisabled(s_w.insts.empty() || s_w.sel >= (int)s_w.insts.size());
        if (ImGui::Button("VS'ye Baglan")) {
            auto& inst = s_w.insts[s_w.sel];
            std::string sln = inst.solutionPath;
            // v7.2: çözüm yolu yoksa ÖNCE kendi geçmişimizde ara (projelerimiz
            // %USERPROFILE%\Documents'ta üretilir — FindSlnOnDisk artık orayı da
            // tarıyor ama geçmiş birebir eşleşme verir)
            if (sln.empty() && !inst.solutionName.empty()) {
                std::string want = inst.solutionName + ".sln";
                for (auto& h : projmgr::History()) {
                    if (!h.sln.empty() && FileExistsA(h.sln) && BaseNameA(h.sln) == want) { sln = h.sln; break; }
                }
            }
            if (!sln.empty()) {
                ConnectFlow(es, sln);
            } else {
                s_w.connectMsg = "Cozum .sln yolu bulunamadi — dosya secim diyalogu aciliyor.";
                std::string picked = OpenDlg("Visual Studio Cozumu (.sln) sec",
                    "Cozum dosyasi\0*.sln\0Tum dosyalar\0*.*\0", projmgr::DefaultLocation());
                if (!picked.empty()) ConnectFlow(es, picked);
                else s_w.connectMsg = "Baglanilamadi — .sln secilmedi. (Not: calisan VS ornegi yine de YENIDEN ACILMAZ.)";
            }
        }
        ImGui::EndDisabled();
        // v7.2: bekleyen proje seçimi — çözümde birden çok .vcxproj (Faz 2.30
        // "Proje Seç" diyaloğu): listeden seç → Bu Projeye Bağlan
        if (!s_w.pickProjects.empty()) {
            ImGui::Separator();
            ImGui::TextWrapped("%s cozumundeki projeler — baglanilacak .vcxproj'yi secin:", s_w.pickSln.c_str());
            const char* pnames[32];
            static char pbufs[32][256];
            int n = 0;
            for (size_t i = 0; i < s_w.pickProjects.size() && i < 32; i++) {
                snprintf(pbufs[i], sizeof pbufs[i], "%s  —  %s",
                         BaseNameA(s_w.pickProjects[i]).c_str(), DirOfA(s_w.pickProjects[i]).c_str());
                pnames[n++] = pbufs[i];
            }
            ImGui::SetNextItemWidth(-1);
            ImGui::ListBox("##pickproj", &s_w.pickSel, pnames, n, 4);
            ImGui::BeginDisabled(s_w.pickSel < 0 || s_w.pickSel >= (int)s_w.pickProjects.size());
            if (ImGui::Button("Bu Projeye Baglan")) {
                std::string pd = DirOfA(s_w.pickProjects[s_w.pickSel]);
                std::string sln2 = s_w.pickSln;
                s_w.pickProjects.clear();
                FinishConnect(es, sln2, pd);
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Iptal")) s_w.pickProjects.clear();
        }
        if (!s_w.connectMsg.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(240, 120, 90, 255));
            ImGui::TextWrapped("%s", s_w.connectMsg.c_str());
            ImGui::PopStyleColor();
        }
        ImGui::Separator();
    }
    // ---- 4) önceki tasarım + boş form ----
    if (ImGui::CollapsingHeader("4) ONCEKI TASARIMI AC / BOS FORMLA DEVAM")) {
        if (ImGui::Button("Ac (.imgod / Forms.info)")) {
            // v7.2: akıllı başlangıç klasörü — aktif/son projenin klasöründen aç
            std::string p = OpenDlg("Proje ac",
                "IMGUI GOD projesi\0*.imgod\0Forms.info\0Forms.info\0Tum dosyalar\0*.*\0", SmartOpenDir());
            if (!p.empty() && forms::LoadProject(p)) { s_status = "Acildi: " + p; es->welcome = 0; }
            else if (!p.empty()) s_status = "Acilamadi: " + p;
        }
        ImGui::SameLine();
        // v7.2: son oturum — editör kapanırken/düzen değişirken otomatik kayıt
        if (projmgr::SessionExists()) {
            if (ImGui::Button("Son oturumu geri yukle")) {
                if (projmgr::SessionLoad()) {
                    s_status = "Son oturum geri yuklendi (" + std::to_string((int)forms::Count()) + " form)";
                    es->welcome = 0;
                } else s_status = "Oturum dosyasi okunamadi";
            }
            ImGui::SameLine();
        }
        if (ImGui::Button("VS'siz bos formla devam et")) {
            es->welcome = 0;
            s_status = "VS'siz mod — bos Form1 (otomatik oturum kaydi acik)";
        }
        ImGui::TextDisabled("Not: VS2019 projelerinin tasarimi <proje klasoru>\\Forms.info + <FormAdi>.info dosyalaridir (M2GodWin32 duzeni). Editor tasarimi degistirdikce bu dosyalar otomatik guncellenir.");
    }
    ImGui::EndChild();
    // alt bilgi satırı
    ImGui::Separator();
    ImGui::Text("SDK: %s | Editor motoru: %s (uretimde: DX9/DX10/DX11/DX12/OpenGL3)",
                sdkint::StatusText().c_str(),
                BackendNameA((EditorBackend)(es ? es->editorBackend : 0)));
    ImGui::End();
}

// ---------------------------------------------------------------------------
//  yardımcı: dosya kaydet/aç akışları
static void DoNewProject() {
    forms::Init();
    g_modelDirty = false;
    s_status = "Yeni proje — Form1";
}
static void DoOpen() {
    // v7.2: akıllı başlangıç klasörü (aktif/son proje) — "Documents'ta dosya yok"
    std::string p = OpenDlg("Proje a\303\247", "IMGUI GOD projesi\0*.imgod\0Forms.info\0Forms.info\0T\303\274m dosyalar\0*.*\0", SmartOpenDir());
    if (!p.empty() && forms::LoadProject(p)) s_status = "A\303\247\304\261ld\304\261: " + p;
    else if (!p.empty()) s_status = "A\303\247\304\261lamad\304\261";
}
static void DoSave(bool saveAs) {
    if (saveAs) {
        std::string p = SaveDlg("Proje kaydet", "IMGUI GOD projesi\0*.imgod\0", "imgod");
        if (p.empty()) return;
        if (forms::SaveProjectAs(p)) s_status = "Kaydedildi: " + p;
        else s_status = "Kaydedilemedi";
        return;
    }
    if (!forms::ProjectDir().empty()) {
        if (forms::SaveFolderProject(forms::ProjectDir())) s_status = "Kaydedildi: " + forms::ProjectDir();
        else s_status = "Kaydedilemedi";
    } else DoSave(true);
}
static void DoSaveFolder() {
    std::string info = SaveDlg("Klas\303\266r projesi kaydet (Forms.info)", "Forms.info\0Forms.info\0", "info");
    if (info.empty()) return;
    if (forms::SaveFolderProject(DirOfA(info))) s_status = "Klas\303\266r projesi: " + DirOfA(info);
    else s_status = "Kaydedilemedi";
}

// ---------------------------------------------------------------------------
//  v7.1 — ÇİFT TIK → İŞLEYİCİYE GİT (M2GodWin32 Faz 2.30 davranışı):
//  "buttona çift tıkladığımda ... o dosyayı VS'de açıyordu ve button1_Click'e
//  götürüyordu." Akış: işleyici adını garantile → PROJEYE SENKRON (stub yazılır)
//  → <Form>.cpp'de satırı bul → VS'de aç + Edit.GoTo.
void GotoEventHandler(const std::string& objName, const std::string& evName, bool isForm) {
    // 1) işleyici adı — modelde kayıtlıysa o, yoksa kural: <nesne>_<Olay>
    std::string h;
    if (isForm) {
        auto it = g_model.formEvents.find(evName);
        h = (it != g_model.formEvents.end() && !it->second.empty()) ? it->second
                                                                     : codegen::HandlerOf(objName, evName);
        g_model.formEvents[evName] = h;      // kalıcı olsun (senkron aynı adı üretsin)
    } else {
        Ctrl* c = g_model.FindByName(objName);
        if (!c) { s_status = "Nesne bulunamadi: " + objName; return; }
        auto it = c->events.find(evName);
        h = (it != c->events.end() && !it->second.empty()) ? it->second
                                                           : codegen::HandlerOf(objName, evName);
        c->events[evName] = h;
    }
    g_modelDirty = true;

    // 2) aktif proje — yoksa kullanıcıya yol göster
    projmgr::ProjectEntry* ap = projmgr::ActiveProject();
    if (!ap) {
        if (!projmgr::History().empty()) {
            // en son proje varsayılan hedef — otomatik bağla (ilk çift tikta)
            projmgr::SetActive(0);
            ap = projmgr::ActiveProject();
        }
    }
    if (!ap) {
        s_status = "Once proje olusturun (Ctrl+Shift+N) veya Projelerim'den acin (Ctrl+Shift+P)";
        return;
    }

    // 3) ANINDA senkron — stub/gövde dosyada garanti olsun ("derledim yoktu" kökü)
    std::string sstat, serr;
    bool synced = projmgr::SyncActiveProject(&sstat, &serr);
    if (!synced) {
        s_status = "Senkron basarisiz: " + serr + " — F7 ile tekrar deneyin";
        return;
    }

    // 4) hedef dosya + satır
    std::string formName = forms::Active()->name;
    std::string cpp = JoinPathA(ap->dir, formName + ".cpp");
    std::string txt;
    int line = 0;
    if (ReadFileTextA(cpp, txt)) line = codegen::FindHandlerLine(txt, formName, h);
    if (line <= 0) {
        s_status = h + " bulunamadi: " + cpp;
        return;
    }

    // 5) VS'de aç + satıra git (DTE → Edit.GoTo; yedek: devenv /edit + Ctrl+G)
    std::string st;
    vsint::GotoFileLine(ap->sln, cpp, line, &st);
    s_status = st + "  →  " + h;
}

void OnWidgetDoubleClick(Ctrl* c) {
    if (!c) return;
    const ElementDef* def = g_catalog.Find(c->type);
    if (!def || def->events.empty()) { s_status = c->name + ": olayi yok"; return; }
    // varsayılan olay = ILK olay (Button→Click, ComboBox→SelectionChanged — WinForms gibi)
    GotoEventHandler(c->name, def->events[0].name, false);
}

void OnFormDoubleClick() {
    // form yüzeyine çift tık = form Load olayı (WinForms davranışı)
    std::string formName = forms::Active()->name;
    GotoEventHandler(formName, "Load", true);
}

// ---------------------------------------------------------------------------
//  kod üretim diyaloğu — D3D SÜRÜMÜ SEÇİMİ (kullanıcı talebi)
static void DrawGenDialog() {
    ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x * 0.5f - 320, ImGui::GetIO().DisplaySize.y * 0.5f - 200));
    ImGui::SetNextWindowSize(ImVec2(640, 400));
    ImGui::Begin(kDlgGen, &s_genDialog, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
    ImGui::TextUnformatted("D3D / Grafik S\303\274r\303\274m\303\274 (derlenecek uygulaman\304\261n motoru):");
    const char* bes[] = { "DirectX 11 (varsay\304\261lan)", "DirectX 9", "DirectX 10", "DirectX 12", "OpenGL 3" };
    ImGui::SetNextItemWidth(300);
    ImGui::Combo("##backend", &codegen::g_settings.backend, bes, IM_ARRAYSIZE(bes));
    // v7.7: hedef türü bilgisi (ara\303\247 \303\247ubu\304\237undaki "Proje: EXE/DLL" d\303\274\304\236mesi)
    ImGui::TextWrapped(forms::ProjectDll()
        ? "\303\234retim hedefi: DLL (enjeksiyon) \342\200\224 dllmain.cpp \303\274retilir; Panel: VAR \342\200\224 formlar oyun penceresinin i\303\247inde (d\304\261\305\237ar\304\261 \303\247\304\261kamaz), Panel: YOK \342\200\224 ba\304\237\304\261ms\304\261z pencereler, Panel: SCENE (v8.1) \342\200\224 formlar oyunun SAHNES\304\260NDE (lpd3d gibi: API tespiti + exe-desen cihaz bulma + EndScene kancas\304\261; D3D8/D3D9 \342\200\224 Metin2 = D3D8); INSERT a\303\247/kapa; F9 an\304\261nda ge\303\247i\305\237 (VAR/YOK/SCENE)"
        : "\303\234retim hedefi: EXE (normal uygulama) \342\200\224 main.cpp (wWinMain) \303\274retilir");
    ImGui::TextUnformatted("Tema (derlenecek uygulama ba\305\237lang\304\261\303\247 temas\304\261):");
    {
        const char* ths[6];
        for (auto& t : theme::List()) ths[t.id] = t.name;
        ImGui::SetNextItemWidth(300);
        ImGui::Combo("##theme", &codegen::g_settings.themeId, ths, 6);
    }
    ImGui::Checkbox("VS2019 \303\247\303\266z\303\274m\303\274 \303\274ret (.sln + .vcxproj v142)", &codegen::g_settings.genVS2019);
    ImGui::Checkbox("MinGW derleme beti\304\237i (build_mingw.sh)", &codegen::g_settings.genMinGW);
    ImGui::Checkbox("x64 hedefi (x86 da dahil edilir)", &codegen::g_settings.x64);
    char pn[128];
    snprintf(pn, sizeof pn, "%s", codegen::g_settings.projectName.c_str());
    ImGui::SetNextItemWidth(300);
    if (ImGui::InputText("Proje ad\304\261", pn, sizeof pn)) codegen::g_settings.projectName = pn;
    ImGui::Separator();
    ImGui::TextWrapped("\304\260mge klas\303\266r\303\274: ImGui SDK kopyalan\304\261r, her form <Ad>.cpp/.h \303\274retilir, olay i\305\237leyicileri bo\305\237 g\303\266vdeyle olu\305\237turulur.");
    if (ImGui::Button("\303\234ret (klas\303\266r se\303\247)", ImVec2(180, 36))) {
        std::string p = SaveDlg("\303\234retim klas\303\266r\303\274", "Klas\303\266r se\303\247im\0\0", "");
        if (!p.empty()) {
            p = DirOfA(p);   // bir dosya seçilirse klasörüne
            if (p.empty()) p = ".";
            if (codegen::EmitProject(p)) {
                s_status = "\303\234retildi: " + p + " (" + std::string(BackendNameA((EditorBackend)codegen::g_settings.backend)) + ")";
                // v7.2: bağlı olsa bile VS YENİDEN başlatılmaz ("2 tane Visual
                // Studio açılıyor" şikayeti) — dosyalar yazıldı, VS zaten açık
            } else s_status = "\303\234retilemedi: " + p;
        }
        s_genDialog = false;
    }
    ImGui::SameLine();
    if (ImGui::Button("\304\260ptal")) s_genDialog = false;
    ImGui::End();
}

// ---------------------------------------------------------------------------
//  paneller
static void DrawToolbox(ImVec2 min, ImVec2 max) {
    ImGui::SetNextWindowPos(min);
    ImGui::SetNextWindowSize(ImVec2(max.x - min.x, max.y - min.y));
    ImGui::Begin("Ara\303\247 Kutusu", nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings);
    static char search[128] = "";
    ImGui::TextUnformatted("Ara (kategori/nesne):");
    ImGui::SetNextItemWidth(-1);
    ImGui::InputText("##tbs", search, sizeof search);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Yazd\303\247\303\247\303\247\303\262nca yaln\303\247z\303\247 e\303\247le\303\247en \303\266\304\237eler g\303\266r\303\274n\303\274r — \303\266r. \"label\", \"button\", \"slider\"");
    ImGui::Separator();
    // HATA DÜZELTİLDİ (5. tur: "arama \303\247al\303\247\303\250\303\250m\303\250yor galiba, label yaz\303\264yorum, button/sliderint
    // gibi \303\250eyler de g\303\266z\303\274k\303\274yor"): eski filtre SADECE kategori bazlıydı — bir \303\266\304\237e
    // e\303\247lerse kategorideki T\303\234M \303\266\304\237eler (button, sliderint...) g\303\266r\303\274n\303\274yordu.
    // Art\303\247k \303\266\304\237e bazlı: yaln\303\247z ad\303\247 ya da kategorisi aramayla e\303\247le\303\247en \303\266\304\237eler listelenir.
    std::wstring sw = LowerW(Utf8ToWideStr(std::string(search)));
    bool anyVisible = false;
    for (auto& cat : g_catalog.categories) {
        std::vector<std::string> visible;
        std::wstring catLow = LowerW(Utf8ToWideStr(cat));
        for (auto& e : g_catalog.catElements[cat]) {
            std::wstring low = LowerW(Utf8ToWideStr(e));
            bool show = sw.empty() || low.find(sw) != std::wstring::npos || catLow.find(sw) != std::wstring::npos;
            if (show) visible.push_back(e);
        }
        if (!sw.empty() && visible.empty()) continue;   // arama: e\303\247le\303\247meyen kategori tamamen gizli
        anyVisible = anyVisible || !visible.empty();
        ImGui::SetNextItemOpen(true, ImGuiCond_Always);
        if (ImGui::TreeNodeEx(cat.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
            for (auto& e : visible) {
                ImGui::PushID(e.c_str());
                // tık = YERLEŞTİRME MODU (arm — ESC iptal); çift tık = aktif forma direkt ekle
                if (ImGui::Selectable(e.c_str(), canvas::IsArmed() && canvas::g_armTool == e,
                                      ImGuiSelectableFlags_AllowDoubleClick)) {
                    if (ImGui::IsMouseDoubleClicked(0)) {
                        canvas::ArmTool(e);
                        canvas::AddArmedToForm();
                        canvas::CancelArm();
                        s_status = "Eklendi: " + e + " (aktif forma)";
                    } else {
                        canvas::ArmTool(e);
                        s_status = "Yerle\305\237tir: " + e + " — forma t\304\261kla (ESC iptal)";
                    }
                }
                if (ImGui::IsItemHovered()) {
                    const ElementDef* d = g_catalog.Find(e);
                    if (d) ImGui::SetTooltip("%s\n%s\nT\304\261kla: yerle\305\237tir · \303\247ift t\304\261kla: forma ekle",
                                             d->cppApi.c_str(), d->kind.c_str());
                }
                ImGui::PopID();
            }
            ImGui::TreePop();
        }
    }
    if (!sw.empty() && !anyVisible)
        ImGui::TextDisabled("E\303\247le\303\247en nesne yok — \303\266r. \"button\", \"text\", \"panel\"");
    ImGui::End();
}

// kod gezgini satırı — SAĞLAM seçim (Selectable) + bağlam menüsü + hiyerarşi
static void DrawCtrlRow(Ctrl* c, int formIdx, int depth) {
    ImGui::PushID(c->name.c_str());
    ImGui::PushID(depth);
    std::string line = c->name + "  :  " + c->type;
    bool sel = g_model.IsSelected(c);
    bool container = IsContainerType(c->type) && !c->nonVisual && c->type != "Menu";
    if (container) {
        ImGuiTreeNodeFlags fl = ImGuiTreeNodeFlags_DefaultOpen | (sel ? ImGuiTreeNodeFlags_Selected : 0);
        bool open = ImGui::TreeNodeEx(line.c_str(), fl);
        if (ImGui::IsItemClicked(0)) {
            if (formIdx != forms::ActiveIndex()) forms::SwitchTo(formIdx);
            canvas::Select(c, ImGui::GetIO().KeyShift || ImGui::GetIO().KeyCtrl);
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("T\304\261kla: se\303\247 · a\303\247/kapa: \303\247ocuklar");
        if (open) {
            for (Ctrl* ch : g_model.ChildrenOf(c)) DrawCtrlRow(ch, formIdx, depth + 1);
            ImGui::TreePop();
        }
    } else {
        if (ImGui::Selectable(line.c_str(), sel)) {
            if (formIdx != forms::ActiveIndex()) forms::SwitchTo(formIdx);
            canvas::Select(c, ImGui::GetIO().KeyShift || ImGui::GetIO().KeyCtrl);
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("T\304\261kla: se\303\247");
    }
    // bağlam menüsü (sağ tık)
    if (ImGui::BeginPopupContextItem("##ctx")) {
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ImGui::CloseCurrentPopup();   // nav kapalı → biz kapatırız
        if (ImGui::MenuItem("Se\303\247")) canvas::Select(c, false);
        ImGui::Separator();
        if (ImGui::MenuItem("Kopyala (Ctrl+C)", nullptr, false, g_model.IsSelected(c))) { g_model.CopySelection(); ImGui::CloseCurrentPopup(); }
        if (ImGui::MenuItem("Kes (Ctrl+X)", nullptr, false, g_model.IsSelected(c))) { g_model.PushUndo(); g_model.CutSelection(); ImGui::CloseCurrentPopup(); }
        ImGui::Separator();
        if (ImGui::MenuItem("\303\226ne Getir")) { g_model.BringToFront(c); ImGui::CloseCurrentPopup(); }
        if (ImGui::MenuItem("Arkaya G\303\266nder")) { g_model.SendToBack(c); ImGui::CloseCurrentPopup(); }
        ImGui::Separator();
        if (ImGui::MenuItem("Sil (Del)")) { g_model.PushUndo(); g_model.SelectOnly(c); g_model.DeleteList(g_model.ValidSelection()); ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
    ImGui::PopID();
    ImGui::PopID();
}

static void DrawCodetree(ImVec2 min, ImVec2 max) {
    ImGui::SetNextWindowPos(min);
    ImGui::SetNextWindowSize(ImVec2(max.x - min.x, max.y - min.y));
    ImGui::Begin("Kod Gezgini", nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings);
    for (size_t i = 0; i < forms::Count(); i++) {
        forms::FormEntry* f = forms::At(i);
        ImGui::PushID((int)i);
        ImGuiTreeNodeFlags fl = ImGuiTreeNodeFlags_DefaultOpen | ((int)i == forms::ActiveIndex() ? ImGuiTreeNodeFlags_Selected : 0);
        bool open = ImGui::TreeNodeEx(f->name.c_str(), fl);
        if (ImGui::IsItemClicked(0)) {
            forms::SwitchTo((int)i);
            g_model.SelectForm();      // forma tıkla = form seçimi
        }
        if (open) {
            // objeler (hiyerarşik: konteyner çocukları ağaçta)
            // AKTİF form → g_model (düzenleme yüzeyi); park edilmiş → girdi modeli
            const Model& fm = ((int)i == forms::ActiveIndex()) ? g_model : f->model;
            for (Ctrl* c : fm.ctrls)
                if (!c->parent) DrawCtrlRow(c, (int)i, 0);
            // form olayları
            if (!f->model.formEvents.empty()) {
                ImGui::Indent(18);
                for (auto& ev : f->model.formEvents)
                    ImGui::BulletText("%s \u2192 %s", (f->name + "_" + ev.first).c_str(), ev.second.c_str());
                ImGui::Unindent(18);
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
    ImGui::End();
}

static void DrawFormList(ImVec2 min, ImVec2 max) {
    ImGui::SetNextWindowPos(min);
    ImGui::SetNextWindowSize(ImVec2(max.x - min.x, max.y - min.y));
    ImGui::Begin("Formlar", nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings);
    for (size_t i = 0; i < forms::Count(); i++) {
        forms::FormEntry* f = forms::At(i);
        ImGui::PushID((int)i);
        size_t nObj = ((int)i == forms::ActiveIndex()) ? g_model.ctrls.size() : f->model.ctrls.size();
        // v7.4: açılış formu YILDIZ ile işaretlenir (derlenince İLK bu form açılır)
        bool isStartup = ((int)i == forms::StartupIndex());
        bool vclosed = forms::ViewClosed((int)i);   // v7.6: X ile yüzeyde kapatılmış
        std::string line = (isStartup ? "\u2605 " : "") + f->name +
                           (vclosed ? "   [y\303\274zeyde kapal\304\261]" : "   (" + std::to_string(nObj) + " nesne)");
        bool active = (int)i == forms::ActiveIndex();
        // 5. tur: seçili form mavi yerine KOYU GRI (siyaha yakın) — arka planla uyumlu;
        // seçilmeyen satır normal kalır. (Kullanıcı: "se\303\247ili olanda koyu gri yani
        // siyaha yak\304\261n gri olabilir")
        if (active) {
            ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.160f, 0.160f, 0.160f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.160f, 0.160f, 0.160f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.160f, 0.160f, 0.160f, 1.00f));
        }
        if (ImGui::Selectable(line.c_str(), active)) forms::SwitchTo((int)i);
        if (vclosed && ImGui::IsItemHovered())
            ImGui::SetTooltip("Bu form tasarım yüzeyinde X ile kapatılmış (proje DOSYASINDA duruyor)\nTıkla — yüzeyde yeniden açılır");
        if (isStartup && ImGui::IsItemHovered())
            ImGui::SetTooltip("A\303\247\304\261l\304\261\305\237 formu — derlenince uygulama \304\260LK bu formu g\303\266sterir");
        // v7.4: sağ tık → bu formu açılış formu yap / geri al
        if (ImGui::BeginPopupContextItem("startupctx")) {
            if (!isStartup && ImGui::MenuItem("A\303\247\304\261l\304\261\305\237 formu yap (\u2605)")) {
                forms::SetStartupForm(f->name);
                g_modelDirty = true;      // senkron main.cpp'yi yeniden üretsin
                s_status = "A\303\247\304\261l\304\261\305\237 formu: " + f->name + " (derlenince ilk bu a\303\247\304\261l\304\261r)";
            }
            if (isStartup && ImGui::MenuItem("A\303\247\304\261l\304\261\305\237 formundan \303\247\304\261kar")) {
                forms::SetStartupForm("");
                g_modelDirty = true;
                s_status = "A\303\247\304\261l\304\261\305\237 formu: " + (forms::Count() ? forms::At(0)->name : "Form1") + " (ilk form)";
            }
            ImGui::EndPopup();
        }
        if (active) ImGui::PopStyleColor(3);
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) {
            s_renameInit = false;                      // popup açılırken tampon tazelenecek
            ImGui::OpenPopup("Yeniden Adland\304\261r");
        }
        ImGui::PopID();
    }
    ImGui::Separator();
    // 5. tur: "alt\304\261ndaki butonlar \303\266zelli\304\237e g\303\266re kendi renkleri olabilir" —
    // Yeni Form = yeşilimsi, Sil = kırmızımsı, Yen. Ad = nötr. Hepsi arka planla uyumlu.
    {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.38f, 0.22f, 0.85f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.50f, 0.28f, 0.95f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.30f, 0.62f, 0.35f, 1.00f));
        if (ImGui::Button("+ Yeni Form")) { forms::NewForm(); s_status = "Yeni form eklendi"; }
        ImGui::PopStyleColor(3);
    }
    ImGui::SameLine();
    {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.52f, 0.16f, 0.14f, 0.85f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.68f, 0.22f, 0.19f, 0.95f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.82f, 0.28f, 0.24f, 1.00f));
        ImGui::BeginDisabled(forms::Count() <= 1);
        if (ImGui::Button("Sil")) { forms::DeleteAt(forms::ActiveIndex()); }
        ImGui::EndDisabled();
        ImGui::PopStyleColor(3);
    }
    ImGui::SameLine();
    if (ImGui::Button("Yen. Ad")) { s_renameInit = false; ImGui::OpenPopup("Yeniden Adland\304\261r"); }
    ImGui::SameLine();
    // v7.4: AKTİF formu açılış formu yap (sağ tıktaki komutun düğme hali)
    {
        bool isStart = forms::Active() && ((int)forms::StartupIndex() == forms::ActiveIndex());
        if (isStart) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.34f, 0.26f, 0.12f, 0.95f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.48f, 0.36f, 0.16f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.62f, 0.48f, 0.22f, 1.0f));
        }
        if (ImGui::Button(isStart ? "A\303\247\304\261l\304\261\305\237: EVET" : "A\303\247\304\261l\304\261\305\237 Yap")) {
            // açılış formu zaten bu formsa → kaldır; değilse bu formu yap
            std::string cur = forms::StartupForm();
            if (forms::Active() && cur == forms::Active()->name) forms::SetStartupForm("");
            else if (forms::Active()) forms::SetStartupForm(forms::Active()->name);
            g_modelDirty = true;
            s_status = "A\303\247\304\261l\304\261\305\237 formu: " + forms::At((size_t)forms::StartupIndex())->name;
        }
        if (isStart) ImGui::PopStyleColor(3);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Derlenince uygulama \304\260LK bu formu a\303\247ar (pencere boyutu/ba\305\237l\304\261\304\237\304\261 da bu formdan gelir).\nForm sat\304\261r\304\261na sa\304\231 t\304\261klay\304\261nca da se\303\247ebilirsin.");
    }
    if (ImGui::BeginPopup("Yeniden Adland\304\261r")) {
        static char nb[128];
        // HATA DÜZELTİLDİ: tampon HER KARE yeniden dolduruluyordu → yazılan ad
        // anında geri yükleniyordu (adlandırma kullanılamaz haldeydi).
        // Artık yalnızca açılış karesinde dolar, sonra kullanıcı serbest yazar.
        if (!s_renameInit) { snprintf(nb, sizeof nb, "%s", forms::Active()->name.c_str()); s_renameInit = true; }
        // ESC = iptal (NavEnableKeyboard kapalı → ImGui kendi kapatmıyor)
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) { s_renameInit = false; ImGui::CloseCurrentPopup(); }
        if (ImGui::InputText("Yeni ad", nb, sizeof nb)) {}
        if (ImGui::IsItemFocused() && ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
            forms::RenameActive(nb); s_renameInit = false; ImGui::CloseCurrentPopup();
        }
        if (ImGui::Button("Tamam")) { forms::RenameActive(nb); s_renameInit = false; ImGui::CloseCurrentPopup(); }
        ImGui::SameLine();
        if (ImGui::Button("\304\260ptal")) { s_renameInit = false; ImGui::CloseCurrentPopup(); }
        if (!ImGui::IsPopupOpen("Yeniden Adland\304\261r")) s_renameInit = false;   // kapandıysa sıfırla
        ImGui::EndPopup();
    }
    ImGui::End();
}

void DrawPropsPanel(ImVec2 min, ImVec2 max);   // props.cpp'de

// ---------------------------------------------------------------------------
//  klavye kısayolları
static void HandleShortcuts(ImGuiIO& io) {
    // metin girişi odaktaysa kısayolları yeme (panellerdeki InputText)
    if (io.WantTextInput) return;
    // AÇIK POPUP varsa kısayollar KAPALI (bağlam menüsü, adlandırma popup'ı...):
    // ESC popup'ı kapatmalı — arkasındaki seçimi silmemeli; ok/Del de menüye
    // karışmamalı.
    // NOT: kare İÇİNDE kapanan popup'ı da hesaba katmak için kare BAŞINDAKİ durum
    // kullanılır (ESC aynı karede popup'ı kapatır; arkasından gelen "seçimi temizle"
    // yan etkisi bu sayede tetiklenmez).
    if (s_popupAtFrameStart) return;
    if (io.KeyCtrl) {
        if (ImGui::IsKeyPressed(ImGuiKey_Z, false)) { g_model.Undo(); s_status = "Geri al\304\261nd\304\261"; }
        else if (ImGui::IsKeyPressed(ImGuiKey_Y, false)) { g_model.Redo(); s_status = "Yinelendi"; }
        else if (ImGui::IsKeyPressed(ImGuiKey_C, false)) {
            // Ctrl+C — seçili nesneleri kopyala (alt kontrollerle birlikte)
            if (g_model.CopySelection()) {
                size_t n = g_model.selList.size();
                s_status = "Kopyaland\304\261: " + std::to_string(n) + " nesne (Ctrl+V ile yap\304\261\305\237t\304\261r)";
            } else s_status = "Kopyalanacak nesne se\303\247ili de\304\237il";
        }
        else if (ImGui::IsKeyPressed(ImGuiKey_X, false)) {
            // Ctrl+X — kes
            if (!g_model.selList.empty()) {
                g_model.PushUndo();
                size_t n = g_model.selList.size();
                if (g_model.CutSelection()) s_status = "Kesildi: " + std::to_string(n) + " nesne";
            }
        }
        else if (ImGui::IsKeyPressed(ImGuiKey_V, false)) {
            // Ctrl+V — yapıştır (yeni adlar TİP sayacıyla: denemebutton → button3)
            if (!g_model.clipboardJson.empty()) {
                g_model.PushUndo();
                int n = g_model.PasteClipboard(GRID_SIZE, GRID_SIZE);
                s_status = "Yap\304\261\305\237t\304\261r\304\261ld\304\261: " + std::to_string(n) + " nesne (yeni adlarla)";
            }
        }
        else if (ImGui::IsKeyPressed(ImGuiKey_A, false)) {
            // Ctrl+A — tümünü seç
            g_model.SelectAll();
            s_status = "T\303\274m\303\274 se\303\247ildi: " + std::to_string(g_model.selList.size()) + " nesne";
        }
        else if (ImGui::IsKeyPressed(ImGuiKey_S, false)) DoSave(false);
        else if (ImGui::IsKeyPressed(ImGuiKey_O, false)) DoOpen();
        else if (ImGui::IsKeyPressed(ImGuiKey_N, false)) {
            // Ctrl+N → yeni tasarım; Ctrl+Shift+N → v7 yeni VS2019 projesi
            if (io.KeyShift) s_newProjOpen = true;
            else DoNewProject();
        }
        else if (ImGui::IsKeyPressed(ImGuiKey_P, false) && io.KeyShift) s_projectsOpen = true;
    } else {
        if (ImGui::IsKeyPressed(ImGuiKey_F6, false)) s_genDialog = true;
        else if (ImGui::IsKeyPressed(ImGuiKey_F8, false)) s_buildOpen = !s_buildOpen;   // v8.2: Derleme Merkezi
        else if (ImGui::IsKeyPressed(ImGuiKey_F7, false)) {
            projmgr::ProjectEntry* ap = projmgr::ActiveProject();
            if (!ap && !projmgr::History().empty()) { projmgr::SetActive(0); ap = projmgr::ActiveProject(); }
            if (ap) {
                std::string st, err;
                if (projmgr::SyncActiveProject(&st, &err)) s_status = "Senkron OK: " + st;
                else s_status = "Yazilamadi: " + err;
            } else s_status = "Once 'Yeni Proje Olustur' ile bir proje yarat";
        }
        else if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_N, false) && io.KeyShift) { s_newProjOpen = true; }   // (yedek — bazı düzenlerde Shift Ctrl'yi düşürür)
        else if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_P, false) && io.KeyShift) { s_projectsOpen = true; }
        else if (ImGui::IsKeyPressed(ImGuiKey_F5, false)) g_gridVisible = !g_gridVisible;
        else if (ImGui::IsKeyPressed(ImGuiKey_Delete, false) && !g_model.selList.empty()) {
            // Del — seçili NESNELERİ sil (form seçiliyken formu silmez)
            g_model.PushUndo();
            size_t n = g_model.selList.size();
            g_model.DeleteList(g_model.ValidSelection());
            s_status = "Silindi: " + std::to_string(n) + " nesne";
        }
        else if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            if (canvas::IsArmed()) { canvas::CancelArm(); s_status = "Yerle\305\237tirme iptal edildi"; }
            else { g_model.SelectForm(); s_status = "Se\303\247im temizlendi"; }
        }
        else if (!g_model.selList.empty()) {
            // ok tuşları: İnce ayar (Shift = ızgara adımı) — seçili GRUBU taşı
            int step = io.KeyShift ? GRID_SIZE : 1;
            int dx = 0, dy = 0;
            if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true)) dx = -step;
            if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, true)) dx = step;
            if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, true)) dy = -step;
            if (ImGui::IsKeyPressed(ImGuiKey_DownArrow, true)) dy = step;
            if (dx || dy) {
                // tuş serisi başında BİR KEZ undo kaydı (tuş atlamaları tek
                // geri alma ile toparlanır)
                static double s_lastArrowT = -10.0;
                double t = ImGui::GetTime();
                if (t - s_lastArrowT > 0.7) g_model.PushUndo();
                s_lastArrowT = t;
                for (Ctrl* c : g_model.ValidSelection()) { c->x += dx; c->y += dy; }
                g_modelDirty = true;
            }
        }
    }
}

// ---------------------------------------------------------------------------
//  selftest otomasyonu — Wine altında bağımsız test için
//  Betik satırları:  add <tip> <x> <y> ; select <isim> ; set <isim> <prop> <değer>
//  form <x> <y> ; newform ; save <yol> ; gen <yol> ; quit ; wait <kare>
static int s_selftestFrame = 0;
static std::vector<std::string> s_selftestLines;
static bool s_selftestActive = false;
static int s_selftestWaitUntil = -1;
// olay enjeksiyon kuyruğu (karelere yayılmış mesajlar)
struct InjectedMsg { int atFrame; UINT msg; WPARAM wp; LPARAM lp; bool keybd = false; };
static std::vector<InjectedMsg> s_inject;
static void Inject(int framesLater, UINT msg, WPARAM wp, LPARAM lp) {
    InjectedMsg m; m.atFrame = s_selftestFrame + framesLater; m.msg = msg; m.wp = wp; m.lp = lp;
    s_inject.push_back(m);
}
// v8.11: GERÇEK tuş durumu (GetKeyState) güncelleyen zamanlanmış tuş olayı.
// ImGui Win32 backend Ctrl/Shift/Alt'ı mesajdan DEĞİL GetKeyState'ten okur;
// PostMessage'le atılan WM_KEYDOWN(VK_CONTROL) tuş durumunu DEĞİŞTİRMEZ →
// io.KeyCtrl hiçbir zaman true olmaz, Ctrl+Z e2e'de yakalanamazdı.
// keybd_event ise sentetik GİRİŞ üretir → GetKeyState güncellenir.
static void InjectKeybd(int framesLater, BYTE vk, bool down) {
    InjectedMsg m; m.atFrame = s_selftestFrame + framesLater;
    m.msg = down ? WM_KEYDOWN : WM_KEYUP; m.wp = vk; m.lp = 0; m.keybd = true;
    s_inject.push_back(m);
}
static void DrainInject() {
    HWND hwnd = (HWND)g_mainHwnd;
    if (!hwnd) return;
    for (size_t i = 0; i < s_inject.size(); ) {
        if (s_inject[i].atFrame <= s_selftestFrame) {
            if (s_inject[i].keybd)
                keybd_event((BYTE)s_inject[i].wp, 0,
                            s_inject[i].msg == WM_KEYDOWN ? 0 : KEYEVENTF_KEYUP, 0);
            else
                PostMessageA(hwnd, s_inject[i].msg, s_inject[i].wp, s_inject[i].lp);
            s_inject.erase(s_inject.begin() + i);
        } else i++;
    }
}
// v8.8 — planlı ekran görüntüsü: sürükleme SIRASINDA (tuş basılıyken) kare yakala
// (snapline kılavuz çizgisi yalnız sürükleme ortasında görünürdür)
static int         s_shotAtFrame = -1;
static std::string s_shotPath;
static void SelftestShotBmp(const std::string& p) {
    HWND hwnd = (HWND)g_mainHwnd;
    if (!hwnd || p.empty()) return;
    RECT rc; GetWindowRect(hwnd, &rc);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    HDC hdcScreen = GetDC(nullptr);
    HDC hdcMem = CreateCompatibleDC(hdcScreen);
    HBITMAP hbmp = CreateCompatibleBitmap(hdcScreen, w, h);
    HGDIOBJ old = SelectObject(hdcMem, hbmp);
    BitBlt(hdcMem, 0, 0, w, h, hdcScreen, rc.left, rc.top, SRCCOPY);
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w; bmi.bmiHeader.biHeight = -h;   // üstten-aşağı
    bmi.bmiHeader.biPlanes = 1; bmi.bmiHeader.biBitCount = 24;
    bmi.bmiHeader.biCompression = BI_RGB;
    int stride = (w * 3 + 3) & ~3;
    std::vector<unsigned char> px((size_t)stride * h);
    GetDIBits(hdcMem, hbmp, 0, h, px.data(), &bmi, DIB_RGB_COLORS);
    BITMAPFILEHEADER fh = {};
    fh.bfType = 0x4D42;
    fh.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
    fh.bfSize = fh.bfOffBits + (DWORD)(stride * h);
    FILE* f = fopen(p.c_str(), "wb");
    if (f) {
        fwrite(&fh, 1, sizeof fh, f);
        fwrite(&bmi.bmiHeader, 1, sizeof(BITMAPINFOHEADER), f);
        fwrite(px.data(), 1, px.size(), f);
        fclose(f);
        s_status = "screenshot " + p;
    } else s_status = "screenshot: dosya a\303\207\304\261lamad\304\261";
    SelectObject(hdcMem, old);
    DeleteObject(hbmp);
    DeleteDC(hdcMem);
    ReleaseDC(nullptr, hdcScreen);
}
// v8.2: Derleme Merkezi eylemleri (tanım aşağıda — selftest erken erişir)
static void DoBuildOne();
static void DoBuildToplu();
static void DoBuildMega();

// v7.2: selftest kancası — başlangıç ekranını aç/kapat (görsel doğrulama;
// --selftest modu normalde welcome'u atlıyor, bu komut geri açar)
static EditorState* s_selftestEs = nullptr;

static void SelftestStep() {
    if (!s_selftestActive) return;
    DrainInject();
    if (s_shotAtFrame >= 0 && s_selftestFrame >= s_shotAtFrame) {   // v8.8: sürükleme-ortası görüntüsü
        SelftestShotBmp(s_shotPath);
        s_shotAtFrame = -1;
    }
    if (s_selftestWaitUntil >= 0) {
        if (s_selftestFrame < s_selftestWaitUntil) return;
        s_selftestWaitUntil = -1;
    }
    while (!s_selftestLines.empty()) {
        std::string line = TrimA(s_selftestLines.front());
        s_selftestLines.erase(s_selftestLines.begin());
        if (line.empty() || line[0] == '#') continue;
        std::istringstream iss(line);
        std::string cmd; iss >> cmd;
        if (cmd == "add") {
            std::string type; int x, y;
            iss >> type >> x >> y;
            Ctrl* c = g_model.Add(type, x, y, nullptr);
            s_status = c ? ("Eklendi: " + c->name) : "Ekleme hatas\304\261";
        } else if (cmd == "select") {
            std::string n; iss >> n;
            canvas::Select(g_model.FindByName(n));
        } else if (cmd == "selectadd") {
            std::string n; iss >> n;
            Ctrl* c = g_model.FindByName(n);
            if (c) g_model.AddSel(c);
        } else if (cmd == "set") {
            std::string n, p; iss >> n >> p;
            std::string rest; std::getline(iss, rest);
            rest = TrimA(rest);
            // tırnak içi değeri soy: "#D25410" → #D25410
            if (rest.size() >= 2 && (rest.front() == '"' || rest.front() == '\'') && rest.back() == rest.front())
                rest = rest.substr(1, rest.size() - 2);
            Ctrl* c = g_model.FindByName(n);
            if (c) {
                if (p == "Name") g_model.Rename(c, rest);
                else {
                    c->props[p] = rest;
                    // WYSIWYG senkronu: boyut prop'ları tasarım boyutunu da günceller
                    if (p == "Width" || p == "SizeArgW") { int v = atoi(rest.c_str()); if (v > 0) c->w = v; }
                    if (p == "Height" || p == "SizeArgH") { int v = atoi(rest.c_str()); if (v > 0) c->h = v; }
                    // ListBox satır sayısı ↔ tasarım yüksekliği (görselle tutarlı)
                    if (p == "HeightItems") {
                        int items = atoi(rest.c_str());
                        if (items >= 1)
                            c->h = (int)(ImGui::GetTextLineHeightWithSpacing() * (items + 0.25f)
                                         + ImGui::GetStyle().FramePadding.y * 2.0f + 0.5f);
                    }
                }
            }
        } else if (cmd == "form") { iss >> g_model.formW >> g_model.formH; g_model.formProps["ClientSize"] = std::to_string(g_model.formW) + ", " + std::to_string(g_model.formH); }
        else if (cmd == "newform") { forms::NewForm(); }
        else if (cmd == "save") { std::string p; std::getline(iss, p); p = TrimA(p); forms::SaveProjectAs(p); }
        else if (cmd == "savefolder") { std::string p; std::getline(iss, p); p = TrimA(p); forms::SaveFolderProject(p); }
        else if (cmd == "gen") { std::string p; std::getline(iss, p); p = TrimA(p);
            // v6 test uyumluluğu: "gen" klasik KOPYA modunda üretir (imgui/ projeye kopyalanır).
            // SDK-referans modu "projcreate" ile test edilir.
            codegen::g_settings.useSdk = false;
            codegen::EmitProject(p); }
        else if (cmd == "gensdk") { std::string p; std::getline(iss, p); p = TrimA(p);
            codegen::g_settings.useSdk = true;
            codegen::EmitProject(p); }
        else if (cmd == "theme") { int t; iss >> t; theme::Apply(t); }
        else if (cmd == "genbackend") { int b; iss >> b; codegen::g_settings.backend = b; }
        // v7.7 — araç çubuğu düğmelerinin test kancaları (Panel: VAR/YOK, Proje: EXE/DLL)
        else if (cmd == "panel") { int v; iss >> v; forms::SetPanelApp(v != 0);
            s_status = forms::PanelApp() ? "PANEL: VAR" : "PANEL: YOK"; }
        else if (cmd == "projectdll") { int v; iss >> v; forms::SetProjectDll(v != 0);
            s_status = forms::ProjectDll() ? "PROJE: DLL" : "PROJE: EXE"; }
        else if (cmd == "panelscene") { int v; iss >> v; forms::SetPanelScene(v != 0);   // v8.0
            s_status = forms::PanelScene() ? "PANEL: SCENE (v8.1)" : (forms::PanelApp() ? "PANEL: VAR" : "PANEL: YOK"); }
        // ---- v7: proje yöneticisi akış testleri ----
        else if (cmd == "projcreate") {
            // projcreate <ad> [vsYili] [backend] — klasör: <cwd>/V7Projeler
            std::string n; int vy = 2019, be = 0;
            iss >> n >> vy >> be;
            projmgr::CreateParams p;
            p.name = n;
            p.folder = JoinPathA(g_exeDirA.empty() ? "." : g_exeDirA, "V7Projeler");
            p.vsYear = vy; p.backend = be; p.openAfter = false;
            std::string err;
            bool ok = projmgr::CreateProject(p, &err);
            s_status = ok ? ("PROJCREATE-OK " + n) : ("PROJCREATE-FAIL " + n + " " + err);
        }
        else if (cmd == "projcount") { int n; iss >> n;
            size_t a = projmgr::Count();
            s_status = (a == (size_t)n) ? ("PROJCOUNT-OK " + std::to_string(a))
                                        : ("PROJCOUNT-FAIL " + std::to_string(a) + " (" + std::to_string(n) + " bekleniyordu)");
        }
        else if (cmd == "projload") { int i; iss >> i;
            std::string note; bool had = false;
            s_status = (i >= 0 && (size_t)i < projmgr::Count() && projmgr::LoadDesign(projmgr::History()[i], &note, &had))
                        ? std::string("PROJLOAD-OK ") + (had ? "DESIGN " : "BLANK ") + note
                        : std::string("PROJLOAD-FAIL");
        }
        else if (cmd == "projloadactive") {
            // v7.2: AKTİF projenin tasarımını yükle (projadopt sonrası indeks
            // kaymalarına dayanıklı — testler için deterministik)
            std::string note; bool had = false;
            projmgr::ProjectEntry* ap = projmgr::ActiveProject();
            if (!ap && !projmgr::History().empty()) { projmgr::SetActive(0); ap = projmgr::ActiveProject(); }
            s_status = (ap && projmgr::LoadDesign(*ap, &note, &had))
                        ? std::string("PROJLOAD-OK ") + (had ? "DESIGN " : "BLANK ") + note
                        : std::string("PROJLOAD-FAIL");
        }
        else if (cmd == "projopenfull") { int i; iss >> i;
            // v7.2: TAM açılış (çift tık akışı) — tasarım + VS + geçmiş
            std::string st;
            s_status = (i >= 0 && (size_t)i < projmgr::Count() && projmgr::OpenProjectFull(projmgr::History()[i], &st))
                        ? ("PROJOPENFULL-OK " + st) : "PROJOPENFULL-FAIL";
        }
        else if (cmd == "projadopt") {
            // v7.2: projadopt <dir> [sln] — geçmişte olmayan projeyi benimse
            // ("çalışan VS'ye bağlan" akışının test kancası)
            std::string d, s; iss >> d;
            std::getline(iss, s); s = TrimA(s);
            projmgr::ProjectEntry* pe = projmgr::AdoptProject(d, s.empty() ? JoinPathA(DirOfA(d), BaseNameA(d) + ".sln") : s);
            s_status = pe ? ("PROJADOPT-OK " + pe->name + " sln=" + pe->sln) : "PROJADOPT-FAIL";
        }
        else if (cmd == "session") {
            // v7.2: session save|load|exists — oturum otomatik kaydı test kancası
            std::string v; iss >> v;
            if (v == "save") s_status = projmgr::SessionSave() ? "SESSION-SAVE-OK" : "SESSION-SAVE-FAIL";
            else if (v == "load") s_status = projmgr::SessionLoad() ? ("SESSION-LOAD-OK " + std::to_string((int)forms::Count()) + " form") : "SESSION-LOAD-FAIL";
            else s_status = projmgr::SessionExists() ? "SESSION-EXISTS-YES" : "SESSION-EXISTS-NO";
        }
        else if (cmd == "projupdate") { int i; iss >> i;
            std::string err;
            s_status = (i >= 0 && (size_t)i < projmgr::Count() && projmgr::UpdateProject(projmgr::History()[i], &err))
                        ? "PROJUPDATE-OK" : ("PROJUPDATE-FAIL " + err);
        }
        else if (cmd == "sdkcheck") {
            s_status = sdkint::IsInstalled() ? ("SDK-OK " + sdkint::StatusText()) : "SDK-FAIL";
        }
        else if (cmd == "projname") { std::string n; iss >> n; codegen::g_settings.projectName = n; }
        else if (cmd == "welcome") {
            // v7.2: welcome on|off — başlangıç ekranı (görsel test kancası)
            std::string v; iss >> v;
            if (s_selftestEs) s_selftestEs->welcome = (v == "on") ? 1 : 0;
            s_status = v == "on" ? "WELCOME-ON" : "WELCOME-OFF";
        }
        else if (cmd == "wait") { int k; iss >> k; s_selftestWaitUntil = s_selftestFrame + k; return; }
        else if (cmd == "arm") { std::string t; iss >> t; canvas::ArmTool(t); s_status = "ARM: " + t; }
        else if (cmd == "click") {
            // gerçek tıklama enjeksiyonu (ImGui Win32 backend'in işlediği WM mesajları)
            int x, y; iss >> x >> y;
            HWND hwnd = (HWND)g_mainHwnd;
            if (hwnd) {
                PostMessageA(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(x, y));
                PostMessageA(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y));
                PostMessageA(hwnd, WM_LBUTTONUP, 0, MAKELPARAM(x, y));
                s_status = "click " + std::to_string(x) + "," + std::to_string(y);
            }
        }
        else if (cmd == "mousedown") {
            // v7.9: sol tuş BASILI — bırakma YOK (alt-tab kaçan WM_LBUTTONUP senaryosu)
            int x, y; iss >> x >> y;
            HWND hwnd = (HWND)g_mainHwnd;
            if (hwnd) {
                PostMessageA(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(x, y));
                PostMessageA(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y));
                s_status = "mousedown " + std::to_string(x) + "," + std::to_string(y);
            }
        }
        else if (cmd == "mouseup") {
            int x, y; iss >> x >> y;
            HWND hwnd = (HWND)g_mainHwnd;
            if (hwnd) {
                PostMessageA(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(x, y));
                PostMessageA(hwnd, WM_LBUTTONUP, 0, MAKELPARAM(x, y));
                s_status = "mouseup " + std::to_string(x) + "," + std::to_string(y);
            }
        }
        else if (cmd == "mousedownobj") {
            // v7.9: nesnenin GERÇEK dikdörtgenine sol tuş BASILI — bırakma YOK
            // (alt-tab kaçan WM_LBUTTONUP senaryosunun nesne versiyonu)
            std::string n; iss >> n;
            HWND hwnd = (HWND)g_mainHwnd;
            float rx, ry, rw, rh;
            if (hwnd && canvas::ObjRectOf(n, &rx, &ry, &rw, &rh)) {
                int cx = (int)(rx + rw * 0.5f), cy = (int)(ry + rh * 0.5f);
                Inject(0, WM_MOUSEMOVE, 0, MAKELPARAM(cx, cy));
                Inject(0, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(cx, cy));
                s_status = "mousedownobj " + n;
            }
        }
        else if (cmd == "killfocus") {
            // v7.9: ALT-TAB benzetimi — editör penceresine WM_KILLFOCUS gönder
            // (ImGui odak kaybını işler + WM_KILLFOCUS durumumuz CancelDrag çağırır)
            HWND hwnd = (HWND)g_mainHwnd;
            if (hwnd) { PostMessageA(hwnd, WM_KILLFOCUS, 0, 0); s_status = "KILLFOCUS"; }
        }
        else if (cmd == "setfocus") {
            HWND hwnd = (HWND)g_mainHwnd;
            if (hwnd) { PostMessageA(hwnd, WM_SETFOCUS, 0, 0); s_status = "SETFOCUS"; }
        }
        else if (cmd == "dblclick") {
            int x, y; iss >> x >> y;
            HWND hwnd = (HWND)g_mainHwnd;
            if (hwnd) {
                PostMessageA(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(x, y));
                PostMessageA(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y));
                PostMessageA(hwnd, WM_LBUTTONUP, 0, MAKELPARAM(x, y));
                PostMessageA(hwnd, WM_LBUTTONDBLCLK, MK_LBUTTON, MAKELPARAM(x, y));
                PostMessageA(hwnd, WM_LBUTTONUP, 0, MAKELPARAM(x, y));
            }
        }
        else if (cmd == "dblclickobj") {
            // dblclickobj <isim> — v7.1: nesnenin GERÇEK dikdörtgenine çift tık
            // (çift tık → işleyiciye git akışının testi). İki tık ARDIŞIK KARELERE
            // yayılır. NOT: Wine/llvmpipe altında kare süresi uzundur — önce
            // "dbltime 5" ile çift tık penceresini büyütün (gerçek kullanıcı
            // çift tıkı <0.3 sn'dir; test yavaş karelerde güvenilir olsun diye).
            std::string n; iss >> n;
            HWND hwnd = (HWND)g_mainHwnd;
            float rx, ry, rw, rh;
            if (hwnd && canvas::ObjRectOf(n, &rx, &ry, &rw, &rh)) {
                int cx = (int)(rx + rw * 0.5f), cy = (int)(ry + rh * 0.5f);
                Inject(0, WM_MOUSEMOVE, 0, MAKELPARAM(cx, cy));
                Inject(0, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(cx, cy));
                Inject(1, WM_LBUTTONUP, 0, MAKELPARAM(cx, cy));
                Inject(3, WM_MOUSEMOVE, 0, MAKELPARAM(cx, cy));
                Inject(3, WM_LBUTTONDBLCLK, MK_LBUTTON, MAKELPARAM(cx, cy));
                Inject(4, WM_LBUTTONUP, 0, MAKELPARAM(cx, cy));
                s_status = "dblclickobj " + n;
            }
        }
        else if (cmd == "dbltime") {
            // dbltime <sn> — çift tık penceresi (test kancası; varsayılan 0.30)
            float t = 0.30f; iss >> t;
            ImGui::GetIO().MouseDoubleClickTime = t;
            char b[64]; snprintf(b, sizeof b, "dbltime %.2f", t);
            s_status = b;
        }
        else if (cmd == "drag") {
            // rubber band / nesne taşıma sürüklemesi — MESAJLAR KARELERE YAYILIR
            // (tek karede down+up = tık olarak birleşir; sürükleme = ayrı kareler)
            int x1, y1, x2, y2; iss >> x1 >> y1 >> x2 >> y2;
            HWND hwnd = (HWND)g_mainHwnd;
            if (hwnd) {
                Inject(0, WM_MOUSEMOVE, 0, MAKELPARAM(x1, y1));
                Inject(0, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x1, y1));
                Inject(1, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x1 + (x2 - x1) / 3, y1 + (y2 - y1) / 3));
                Inject(2, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x1 + 2 * (x2 - x1) / 3, y1 + 2 * (y2 - y1) / 3));
                Inject(3, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x2, y2));
                Inject(4, WM_LBUTTONUP, 0, MAKELPARAM(x2, y2));
            }
        }
        else if (cmd == "key") {
            // key <ad> [ctrl] — ad: a-z, del, esc, left/right/up/down, enter, f5, f6
            // v8.11: CTRL+tuş kombinasyonları KARELERE YAYILIR (Inject): Ctrl down
            // → +2 kare tuş down → +3 tuş up → +5 Ctrl up. Eski kod dört mesajı da
            // TEK pompanın içine post ediyordu: tuşun down kenarı hiçbir kare
            // sınırında tutulmuyor, Ctrl bırakılmış görünüyor ve kısayol
            // yakalanamıyordu (wine e2e'de "key z 1" Ctrl+Z'yi tetiklemiyordu).
            std::string k; int ctrl = 0; iss >> k >> ctrl;
            UINT vk = 0;
            if (k.size() == 1 && k[0] >= 'a' && k[0] <= 'z') vk = (UINT)(k[0] - 'a' + 'A');
            else if (k == "del" || k == "delete") vk = VK_DELETE;
            else if (k == "esc" || k == "escape") vk = VK_ESCAPE;
            else if (k == "left") vk = VK_LEFT;
            else if (k == "right") vk = VK_RIGHT;
            else if (k == "up") vk = VK_UP;
            else if (k == "down") vk = VK_DOWN;
            else if (k == "enter") vk = VK_RETURN;
            else if (k == "f5") vk = VK_F5;
            else if (k == "f6") vk = VK_F6;
            HWND hwnd = (HWND)g_mainHwnd;
            if (hwnd && vk) {
                if (!ctrl) {
                    PostMessageA(hwnd, WM_KEYDOWN, vk, 0);
                    PostMessageA(hwnd, WM_KEYUP, vk, 0);
                } else {
                    // v8.11: Ctrl GERÇEK tuş durumuyla basılı (keybd_event —
                    // GetKeyState güncellenir; ImGui KeyCtrl'ü buradan okur),
                    // tuş kendisi karelere yayılmış mesajla (down kenarı korunur)
                    InjectKeybd(0, VK_CONTROL, true);
                    Inject(2, WM_KEYDOWN, vk, 0);
                    Inject(3, WM_KEYUP, vk, 0);
                    InjectKeybd(5, VK_CONTROL, false);
                }
            }
        }
        else if (cmd == "paste") { g_model.PasteClipboard(GRID_SIZE, GRID_SIZE); }
        else if (cmd == "copy") { g_model.CopySelection(); }
        else if (cmd == "cut") { g_model.CutSelection(); }
        else if (cmd == "selectall") { g_model.SelectAll(); }
        else if (cmd == "selcount") {
            // seçim sayısını status'a yaz — test doğrulaması
            s_status = "SEL:" + std::to_string(g_model.selList.size()) +
                       " CLIP:" + std::to_string(!g_model.clipboardJson.empty());
        }
        else if (cmd == "pushundo") {
            // v8.11: pushundo — anlık görüntüyü geri alma yığına it (test kancası)
            g_model.PushUndo();
            s_status = "PUSHUNDO";
        }
        else if (cmd == "undo") {
            // v8.11: undo — modeli bir adım geri al (Ctrl+Z ile aynı yol)
            s_status = g_model.Undo() ? "UNDO-OK" : "UNDO-FAIL";
        }
        else if (cmd == "redo") {
            // v8.11: redo — modeli bir adım ileri al (Ctrl+Y ile aynı yol)
            s_status = g_model.Redo() ? "REDO-OK" : "REDO-FAIL";
        }
        else if (cmd == "selfocus") {
            // v8.11: selfocus [dosya] — odak (birincil seçim) kimde?
            // "FOCUS:<nesne-adı>" ya da "FOCUS:FORM" — Ctrl+Z/Y odak testi kanıtı
            std::string p; std::getline(iss, p); p = TrimA(p);
            Ctrl* pr = g_model.Primary();
            std::string line = (g_model.formSelected || !pr)
                                   ? "FOCUS:FORM\n" : ("FOCUS:" + pr->name + "\n");
            while (!line.empty() && (line.back() == '\n')) line.pop_back();
            s_status = line;
            if (!p.empty()) WriteFileTextA(p, line + "\n");
        }
        else if (cmd == "rclick") {
            // sağ tık enjeksiyonu (bağlam menüsü / seçim testleri)
            int x, y; iss >> x >> y;
            HWND hwnd = (HWND)g_mainHwnd;
            if (hwnd) {
                PostMessageA(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(x, y));
                PostMessageA(hwnd, WM_RBUTTONDOWN, MK_RBUTTON, MAKELPARAM(x, y));
                PostMessageA(hwnd, WM_RBUTTONUP, 0, MAKELPARAM(x, y));
                s_status = "rclick " + std::to_string(x) + "," + std::to_string(y);
            }
        }
        else if (cmd == "rclickobj") {
            // rclickobj <isim> — nesnenin GERÇEK çizim dikdörtgeni ortasına sağ tık
            std::string n; iss >> n;
            HWND hwnd = (HWND)g_mainHwnd;
            float rx, ry, rw, rh;
            if (hwnd && canvas::ObjRectOf(n, &rx, &ry, &rw, &rh)) {
                int cx = (int)(rx + rw * 0.5f), cy = (int)(ry + rh * 0.5f);
                Inject(0, WM_MOUSEMOVE, 0, MAKELPARAM(cx, cy));
                Inject(0, WM_RBUTTONDOWN, MK_RBUTTON, MAKELPARAM(cx, cy));
                Inject(1, WM_RBUTTONUP, 0, MAKELPARAM(cx, cy));
                s_status = "rclickobj " + n;
            }
        }
        else if (cmd == "dragform") {
            // dragform <dx> <dy> — formun GERÇEK sağ-alt köşe tutamacından sürükleme
            // (form boyutlandırma birikim hatası testi: sonuç kesin delta olmalı)
            int dx, dy; iss >> dx >> dy;
            HWND hwnd = (HWND)g_mainHwnd;
            float fx, fy, fw, fh;
            canvas::GetFormRect(&fx, &fy, &fw, &fh);
            if (hwnd) {
                int x1 = (int)(fx + fw), y1 = (int)(fy + fh);
                int x2 = x1 + dx, y2 = y1 + dy;
                Inject(0, WM_MOUSEMOVE, 0, MAKELPARAM(x1, y1));
                Inject(0, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x1, y1));
                Inject(1, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x1 + dx / 3, y1 + dy / 3));
                Inject(2, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x1 + 2 * dx / 3, y1 + 2 * dy / 3));
                Inject(3, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x2, y2));
                Inject(4, WM_LBUTTONUP, 0, MAKELPARAM(x2, y2));
                s_status = "dragform " + std::to_string(dx) + "," + std::to_string(dy);
            }
        }
        else if (cmd == "wheel") {
            // wheel <x> <y> <delta> — fare tekerleği (panel kaydırma testleri)
            int x, y, d; iss >> x >> y >> d;
            HWND hwnd = (HWND)g_mainHwnd;
            if (hwnd) {
                PostMessageA(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(x, y));
                PostMessageA(hwnd, WM_MOUSEWHEEL, (WPARAM)(d << 16), MAKELPARAM(x, y));
                s_status = "wheel " + std::to_string(d);
            }
        }
        else if (cmd == "snap") {
            // snap on|off — ızgara yuvarlama anahtarını çevir (test hassasiyeti)
            std::string v; iss >> v;
            g_snapEnabled = (v != "off");
        }
        else if (cmd == "hidelabels") {
            // 6. TUR: hidelabels on|off — yan-metin etiketlerini kapat/aç (WYSIWYG:
            // canvas + üretilen kod aynı davranır). Test kancası + kullanıcı ayarı.
            std::string v; iss >> v;
            g_hideLabels = (v == "on");
            s_status = g_hideLabels ? "HIDELABELS ON" : "HIDELABELS OFF";
        }
        else if (cmd == "objpos") {
            // 6. TUR: objpos <isim> [dosya] — nesnenin FORM-göreli MUTLAK konumunu
            // yazar (konteyner içi çocukların taşıyıcıyla hareket testi).
            std::string n, p; iss >> n;
            std::getline(iss, p); p = TrimA(p);
            Ctrl* c = g_model.FindByName(n);
            if (c) {
                ImVec2 ab = canvas::CtrlAbsPos(c);
                char buf[128];
                snprintf(buf, sizeof buf, "%s:@%d,%d\n", n.c_str(), (int)ab.x, (int)ab.y);
                s_status = buf;
                if (!p.empty()) {
                    FILE* f = fopen(p.c_str(), "a");
                    if (f) { fputs(buf, f); fclose(f); }
                }
            } else s_status = "objpos: bulunamadi " + n;
        }
        else if (cmd == "dragobjv") {
            // 6. TUR: dragobjv <isim> <dy> — ALT kenar tutamacından dikey sürükleme
            // (tutamaç 5 — "yukarı aşağı büyütüp küçültemiyorum" testi: TextBox vb).
            std::string n; int dy; iss >> n >> dy;
            HWND hwnd = (HWND)g_mainHwnd;
            float rx, ry, rw, rh;
            if (hwnd && canvas::ObjRectOf(n, &rx, &ry, &rw, &rh)) {
                int x1 = (int)(rx + rw * 0.5f), y1 = (int)(ry + rh);   // alt kenar ortası (tutamaç 5)
                Inject(0, WM_MOUSEMOVE, 0, MAKELPARAM(x1, y1));
                Inject(0, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x1, y1));
                Inject(1, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x1, y1 + dy / 2));
                Inject(3, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x1, y1 + dy));
                Inject(4, WM_LBUTTONUP, 0, MAKELPARAM(x1, y1 + dy));
                s_status = "dragobjv " + n + " " + std::to_string(dy);
            }
        }
        else if (cmd == "dropobj") {
            // 6. TUR: dropobj <isim> <hedefKonteyner> — nesneyi sürükle-bırak ile
            // hedef konteynerin MERKEZİNE taşı (sürükle-bırak reparent testi:
            // kullanıcı "nesneleri groupboxun içine koyamıyorum" akışının ta kendisi).
            std::string n, tgt; iss >> n >> tgt;
            HWND hwnd = (HWND)g_mainHwnd;
            float sx, sy, sw, sh, tx, ty, tw, th;
            if (hwnd && canvas::ObjRectOf(n, &sx, &sy, &sw, &sh) && canvas::ObjRectOf(tgt, &tx, &ty, &tw, &th)) {
                int x1 = (int)(sx + sw * 0.5f), y1 = (int)(sy + sh * 0.5f);
                int x2 = (int)(tx + tw * 0.5f), y2 = (int)(ty + th * 0.5f);
                Inject(0, WM_MOUSEMOVE, 0, MAKELPARAM(x1, y1));
                Inject(0, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x1, y1));
                Inject(1, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x1 + (x2 - x1) / 2, y1 + (y2 - y1) / 2));
                Inject(3, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x2, y2));
                Inject(5, WM_LBUTTONUP, 0, MAKELPARAM(x2, y2));
                s_status = "dropobj " + n + " -> " + tgt;
            }
        }
        else if (cmd == "dragmove") {
            // 6. TUR: dragmove <isim> <dx> <dy> — nesne GÖVDESİNDEN sürükleme
            // (konteyner taşıma testi: içindeki çocuklar da hareket etmeli).
            std::string n; int dx, dy; iss >> n >> dx >> dy;
            HWND hwnd = (HWND)g_mainHwnd;
            float rx, ry, rw, rh;
            if (hwnd && canvas::ObjRectOf(n, &rx, &ry, &rw, &rh)) {
                int x1 = (int)(rx + rw * 0.5f), y1 = (int)(ry + rh * 0.5f);
                int x2 = x1 + dx, y2 = y1 + dy;
                Inject(0, WM_MOUSEMOVE, 0, MAKELPARAM(x1, y1));
                Inject(0, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x1, y1));
                Inject(1, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x1 + dx / 3, y1 + dy / 3));
                Inject(2, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x1 + 2 * dx / 3, y1 + 2 * dy / 3));
                Inject(4, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x2, y2));
                Inject(5, WM_LBUTTONUP, 0, MAKELPARAM(x2, y2));
                s_status = "dragmove " + n + " " + std::to_string(dx) + "," + std::to_string(dy);
            }
        }
        else if (cmd == "dropform") {
            // 6. TUR: dropform <isim> <fx> <fy> — nesneyi FORM-göreli noktaya
            // sürükle-bırak (içerisine/dışarısına taşıma testleri için kesin nokta).
            std::string n; int fx, fy; iss >> n >> fx >> fy;
            HWND hwnd = (HWND)g_mainHwnd;
            float sx, sy, sw, sh, rx, ry, rw, rh;
            canvas::GetFormRect(&rx, &ry, &rw, &rh);
            if (hwnd && canvas::ObjRectOf(n, &sx, &sy, &sw, &sh)) {
                int x1 = (int)(sx + sw * 0.5f), y1 = (int)(sy + sh * 0.5f);
                int x2 = (int)rx + fx, y2 = (int)ry + fy;
                Inject(0, WM_MOUSEMOVE, 0, MAKELPARAM(x1, y1));
                Inject(0, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x1, y1));
                Inject(1, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x1 + (x2 - x1) / 2, y1 + (y2 - y1) / 2));
                Inject(3, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x2, y2));
                Inject(5, WM_LBUTTONUP, 0, MAKELPARAM(x2, y2));
                s_status = "dropform " + n + " " + std::to_string(fx) + "," + std::to_string(fy);
            }
        }
        else if (cmd == "statusfile") {
            // statusfile <yol> — durum metnini dosyaya yaz (test doğrulama kancası)
            std::string p; std::getline(iss, p);
            p = TrimA(p);
            if (!p.empty()) WriteFileTextA(p, s_status + "\n");
        }
        else if (cmd == "dragobj") {
            // dragobj <isim> <dx> <dy> — nesnenin SAĞ kenar tutamacından sürükleme
            // (yalnız-genişlik tiplerde sağ/sol tutamaç vardır — maskeli boyutlandırma testi)
            std::string n; int dx, dy; iss >> n >> dx >> dy;
            HWND hwnd = (HWND)g_mainHwnd;
            float rx, ry, rw, rh;
            if (hwnd && canvas::ObjRectOf(n, &rx, &ry, &rw, &rh)) {
                int x1 = (int)(rx + rw), y1 = (int)(ry + rh * 0.5f);   // sağ kenar ortası (tutamaç 3)
                Inject(0, WM_MOUSEMOVE, 0, MAKELPARAM(x1, y1));
                Inject(0, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x1, y1));
                Inject(1, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x1 + dx / 2, y1 + dy / 2));
                Inject(3, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x1 + dx, y1 + dy));
                Inject(4, WM_LBUTTONUP, 0, MAKELPARAM(x1 + dx, y1 + dy));
                s_status = "dragobj " + n;
            }
        }
        else if (cmd == "objsize") {
            // objsize <isim> [dosya] — nesnenin GERÇEK ÇİZİM boyutunu (WxH) yazar.
            // Test kancası: özellikteki Boyut ile görsel boyut aynı mı? (WYSIWYG)
            std::string n, p; iss >> n;
            std::getline(iss, p); p = TrimA(p);
            float rx, ry, rw, rh;
            if (canvas::ObjRectOf(n, &rx, &ry, &rw, &rh)) {
                char buf[128];
                snprintf(buf, sizeof buf, "%s:%dx%d\n", n.c_str(), (int)(rw + 0.5f), (int)(rh + 0.5f));
                s_status = buf;
                if (!p.empty()) {
                    FILE* f = fopen(p.c_str(), "a");
                    if (f) { fputs(buf, f); fclose(f); }
                }
            } else {
                s_status = "objsize: bulunamadi " + n;
            }
        }
        else if (cmd == "type") {
            // type <metin> — WM_CHAR dizisi enjekte (odaklı InputText'e yazma testi)
            std::string s; std::getline(iss, s); s = TrimA(s);
            HWND hwnd = (HWND)g_mainHwnd;
            if (hwnd && !s.empty()) {
                for (unsigned char ch : s) PostMessageA(hwnd, WM_CHAR, (WPARAM)ch, 0);
                s_status = "type " + s;
            }
        }
        else if (cmd == "draghold") {
            // v8.8: draghold <isim> <dx> <dy> — nesneyi GÖVDESİNDEN sürükle ve
            // tuş BASILI TUT (bırakma yok). Snapline kılavuz çizgisi ekranda
            // KALIR → dışarıdan (x11snap) ekran görüntüsü alınabilir.
            std::string n; int dx, dy; iss >> n >> dx >> dy;
            HWND hwnd = (HWND)g_mainHwnd;
            float rx, ry, rw, rh;
            if (hwnd && canvas::ObjRectOf(n, &rx, &ry, &rw, &rh)) {
                int x1 = (int)(rx + rw * 0.5f), y1 = (int)(ry + rh * 0.5f);
                Inject(0, WM_MOUSEMOVE, 0, MAKELPARAM(x1, y1));
                Inject(0, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x1, y1));
                Inject(2, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x1 + dx / 2, y1 + dy / 2));
                Inject(4, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x1 + dx, y1 + dy));
                s_status = "draghold " + n;
            }
        }
        else if (cmd == "release") {
            // v8.8: release — sol tuşu MEVCUT konumda bırak (fare ZIPLAMAZ;
            // draghold ile tutulan sürükleme güvenle tamamlanır)
            HWND hwnd = (HWND)g_mainHwnd;
            if (hwnd) {
                POINT pt; GetCursorPos(&pt); ScreenToClient(hwnd, &pt);
                PostMessageA(hwnd, WM_LBUTTONUP, 0, MAKELPARAM(pt.x, pt.y));
                s_status = "release";
            }
        }
        else if (cmd == "sizehold") {
            // v8.13: sizehold <isim> <kenar> <dx> <dy> — nesneyi TUTAMACINDAN
            // sürükler ve tuş BASILI tutar (boyutlandırma snapline e2e kanıtı).
            // Kenar: tl/t/tr/r/br/b/bl/l (veya 0-7) — HandleCorners: 0=TL 1=üst
            // 2=TR 3=sağ 4=BR 5=alt 6=BL 7=sol. Nesne SEÇİLİ olmalı: scriptte
            // önce 'select <isim>' (doğrudan seçim — fare mesajlarıyla seçim
            // yapıp tutamağı aynı karede yakalamak zamanlamaya bağlıydı).
            std::string n, edge; int dx, dy; iss >> n >> edge >> dx >> dy;
            HWND hwnd = (HWND)g_mainHwnd;
            float rx, ry, rw, rh;
            static const char* kEdges[8] = { "tl", "t", "tr", "r", "br", "b", "bl", "l" };
            int h = -1;
            for (int i = 0; i < 8; ++i) if (edge == kEdges[i]) h = i;
            if (h < 0 && edge.size() == 1 && edge[0] >= '0' && edge[0] <= '7') h = edge[0] - '0';
            if (hwnd && h >= 0 && canvas::ObjRectOf(n, &rx, &ry, &rw, &rh)) {
                static const float kOX[8] = { 0, 0.5f, 1, 1, 1, 0.5f, 0, 0 };
                static const float kOY[8] = { 0, 0,   0, 0.5f, 1, 1,   1, 0.5f };
                int x1 = (int)(rx + rw * kOX[h]), y1 = (int)(ry + rh * kOY[h]); // tutamaç
                Inject(0, WM_MOUSEMOVE, 0, MAKELPARAM(x1, y1));            // tutamaç üstünde
                Inject(0, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x1, y1)); // tutamaç yakalandı
                Inject(2, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x1 + dx / 2, y1 + dy / 2));
                Inject(4, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x1 + dx, y1 + dy));
                s_status = "sizehold " + n + " " + edge;
            }
        }
        else if (cmd == "snaplines") {
            // v8.10: snaplines [dosya] — o anki (draghold sırasındaki) kılavuz
            // çizgi kumesini yazar: eksen,tur,konum,uzanim. tur: 0=sol/ust kenar,
            // 1=merkez, 2=sag/alt kenar. E2E kanıtı: eş boyutlu nesnede İKİ kenar
            // çizgisi (üst+alt / sol+sağ) VE merkez (ortaya) hattı görünür.
            std::string p; std::getline(iss, p); p = TrimA(p);
            snap::GuideSet gx, gy;
            canvas::GetSnapGuides(&gx, &gy);
            std::string out; int cnt = 0;
            char b[160];
            for (int k = 0; k < 3; ++k) {
                if (gx.e[k].active) { snprintf(b, sizeof b, "X,%d,%.1f,%.1f,%.1f\n", k, gx.e[k].pos, gx.e[k].from, gx.e[k].to); out += b; cnt++; }
                if (gy.e[k].active) { snprintf(b, sizeof b, "Y,%d,%.1f,%.1f,%.1f\n", k, gy.e[k].pos, gy.e[k].from, gy.e[k].to); out += b; cnt++; }
            }
            if (out.empty()) out = "NONE\n";
            s_status = "SNAPLINES " + std::to_string(cnt);
            if (!p.empty()) WriteFileTextA(p, out);
        }
        else if (cmd == "dragsnap") {
            // v8.8: dragsnap <isim> <dx> <dy> <bmp> — nesne GÖVDESİNDEN sürükle;
            // hedef noktaya varınca (tuş HÂLÂ BASILI) ekran görüntüsü al (kılavuz
            // çizgisi görünür olmalı), sonra AYNI noktada bırak (fare zıplamaz —
            // snapline konumu ölçümü bozulmaz).
            std::string n, bmp; int dx, dy; iss >> n >> dx >> dy;
            std::getline(iss, bmp); bmp = TrimA(bmp);
            HWND hwnd = (HWND)g_mainHwnd;
            float rx, ry, rw, rh;
            if (hwnd && canvas::ObjRectOf(n, &rx, &ry, &rw, &rh)) {
                int x1 = (int)(rx + rw * 0.5f), y1 = (int)(ry + rh * 0.5f);
                int x2 = x1 + dx, y2 = y1 + dy;
                Inject(0, WM_MOUSEMOVE, 0, MAKELPARAM(x1, y1));
                Inject(0, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x1, y1));
                Inject(2, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x1 + dx / 2, y1 + dy / 2));
                Inject(4, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x2, y2));
                s_shotAtFrame = s_selftestFrame + 6;    // tuş basılıyken görüntü
                s_shotPath = bmp;
                Inject(9, WM_LBUTTONUP, 0, MAKELPARAM(x2, y2));
                s_status = "dragsnap " + n;
            }
        }
        else if (cmd == "screenshot") {
            // screenshot <yol> — editör penceresini BMP olarak yakala (görsel doğrulama:
            // tema kroması, araç kutusu arama, canvas WYSIWYG incelemesi)
            // v8.8: gövde SelftestShotBmp'e taşındı (dragsnap da kullanıyor)
            std::string p; std::getline(iss, p); p = TrimA(p);
            if (!p.empty()) SelftestShotBmp(p);
        }
        else if (cmd == "clickform") {
            // clickform <fx> <fy> — FORM-göreli koordinata tıkla (boş alan = form
            // seçimi testi; koordinat hesabına gerek yok — GetFormRect kancası)
            int fx, fy; iss >> fx >> fy;
            HWND hwnd = (HWND)g_mainHwnd;
            float rx, ry, rw, rh;
            if (hwnd) {
                canvas::GetFormRect(&rx, &ry, &rw, &rh);
                int cx = (int)rx + fx, cy = (int)ry + fy;
                Inject(0, WM_MOUSEMOVE, 0, MAKELPARAM(cx, cy));
                Inject(0, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(cx, cy));
                Inject(1, WM_LBUTTONUP, 0, MAKELPARAM(cx, cy));
                s_status = "clickform " + std::to_string(fx) + "," + std::to_string(fy);
            }
        }
        else if (cmd == "expectsel") {
            // expectsel <isim|-> — birincil seçimi doğrula ("-" = form seçili)
            std::string n; iss >> n;
            Ctrl* p = g_model.Primary();
            std::string actual = (p && !g_model.formSelected) ? p->name : "-";
            s_status = (n == actual) ? ("SELOK " + actual) : ("SELFAIL " + actual + " (" + n + " bekleniyordu)");
        }
        else if (cmd == "clickobj") {
            // clickobj <isim> — nesnenin GERÇEK çizim dikdörtgeninin ortasına tık
            // (yerleştirme/seçim testleri — koordinat hesabına gerek yok)
            std::string n; iss >> n;
            HWND hwnd = (HWND)g_mainHwnd;
            float rx, ry, rw, rh;
            if (hwnd && canvas::ObjRectOf(n, &rx, &ry, &rw, &rh)) {
                int cx = (int)(rx + rw * 0.5f), cy = (int)(ry + rh * 0.5f);
                Inject(0, WM_MOUSEMOVE, 0, MAKELPARAM(cx, cy));
                Inject(0, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(cx, cy));
                Inject(1, WM_LBUTTONUP, 0, MAKELPARAM(cx, cy));
                s_status = "clickobj " + n;
            }
        }
        else if (cmd == "expectparent") {
            // expectparent <çocuk> <ebeveyn|-> — parent ilişkisi doğrulaması (test kancası)
            std::string childName, parentName;
            iss >> childName >> parentName;
            Ctrl* cc = g_model.FindByName(childName);
            std::string actual = cc && cc->parent ? cc->parent->name : "-";
            s_status = (parentName == actual) ? ("PARENTOK " + childName + "->" + actual)
                                              : ("PARENTFAIL " + childName + "->" + actual + " (" + parentName + " bekleniyordu)");
        }
        // ---- v8.2: DERLEME MERKEZİ test kancaları ----
        else if (cmd == "buildset") {
            // buildset <bit 0=x64|1=x86> <cfg 0=Release|1=Debug> <dx 0..5 (5=dx8)>
            int b = 0, c = 0, dx = 0;
            iss >> b >> c >> dx;
            s_buildBit = b ? 1 : 0;
            s_buildCfg = c ? 1 : 0;
            if (dx >= 0 && dx <= 5) codegen::g_settings.backend = dx;   // v8.4: 5 = DX8
            char buf[96];
            snprintf(buf, sizeof buf, "BUILDSET bit=%s cfg=%s dx=%s",
                     s_buildBit ? "x86" : "x64", s_buildCfg ? "Debug" : "Release",
                     BackendIdA((EditorBackend)codegen::g_settings.backend));
            s_status = buf;
        }
        else if (cmd == "buildopen") { s_buildOpen = true; s_status = "BUILD-OPEN"; }
        else if (cmd == "buildone") { s_buildOpen = true; DoBuildOne();
            s_status = buildint::IsRunning() ? ("BUILD-START-OK 1 " + s_status) : ("BUILD-START-FAIL " + s_status); }
        else if (cmd == "buildtoplu") { s_buildOpen = true; DoBuildToplu();
            s_status = buildint::IsRunning() ? ("BUILD-START-OK " + std::to_string(buildint::Jobs().size()) + " " + s_status) : ("BUILD-START-FAIL " + s_status); }
        else if (cmd == "buildmega") { s_buildOpen = true; DoBuildMega();
            s_status = buildint::IsRunning() ? ("BUILD-START-OK " + std::to_string(buildint::Jobs().size()) + " " + s_status) : ("BUILD-START-FAIL " + s_status); }
        else if (cmd == "buildwait") {
            // buildwait [maxKare] — kuyruk bitene dek bekle (varsayılan 1200 kare)
            int maxf = 1200; iss >> maxf;
            if (maxf <= 0) maxf = 1200;
            s_selftestLines.insert(s_selftestLines.begin(),
                                   "buildwait2 " + std::to_string(s_selftestFrame + maxf));
            return;   // sonraki karede buildwait2 işlenir
        }
        else if (cmd == "buildwait2") {
            int deadline = 0; iss >> deadline;
            if (!buildint::IsRunning()) { s_status = "BUILD-WAIT-OK"; }
            else if (s_selftestFrame >= deadline) { s_status = "BUILD-WAIT-TIMEOUT"; }
            else {
                s_selftestLines.insert(s_selftestLines.begin(),
                                       "buildwait2 " + std::to_string(deadline));
                s_selftestWaitUntil = s_selftestFrame + 2;
                return;
            }
        }
        else if (cmd == "buildstate") {
            // durum tek satır: BUILD idle|needsync|building|done ok=N fail=N i=M/T
            const char* st = buildint::GetState() == buildint::State::Idle ? "idle"
                           : buildint::GetState() == buildint::State::NeedSync ? "needsync"
                           : buildint::GetState() == buildint::State::Building ? "building" : "done";
            char buf[96];
            snprintf(buf, sizeof buf, "BUILD %s ok=%d fail=%d i=%d/T=%zu", st,
                     buildint::OkCount(), buildint::FailCount(),
                     buildint::CurrentIndex(), buildint::Jobs().size());
            s_status = buf;
        }
        else if (cmd == "builddx") {
            // mevcut üretim DX'i (mega geri-yükleme testi)
            s_status = std::string("BUILDDX ") + BackendIdA((EditorBackend)codegen::g_settings.backend);
        }
        else if (cmd == "buildresults") {
            // buildresults <dosya> — sonuç tablosunu dosyaya yaz (e2e doğrulama)
            std::string f; std::getline(iss, f); f = TrimA(f);
            FILE* fp = fopen(f.c_str(), "wb");
            if (fp) {
                auto& jobs = buildint::Jobs();
                auto& res = buildint::Results();
                fprintf(fp, "total=%zu ok=%d fail=%d backend=%s\n", jobs.size(),
                        buildint::OkCount(), buildint::FailCount(),
                        BackendIdA((EditorBackend)codegen::g_settings.backend));
                for (size_t i = 0; i < jobs.size() && i < res.size(); i++) {
                    const char* st = res[i].status == buildint::JobStatus::Ok ? "OK"
                                   : res[i].status == buildint::JobStatus::Failed ? "FAIL"
                                   : res[i].status == buildint::JobStatus::SyncFailed ? "SYNCFAIL"
                                   : res[i].status == buildint::JobStatus::Cancelled ? "CANCEL"
                                   : "PEND";
                    fprintf(fp, "%zu\t%s\t%s\t%s\t%s\texit=%d\terr=%d\t%s\n", i,
                            st, buildint::JobLabel(jobs[i]).c_str(), jobs[i].platform.c_str(),
                            jobs[i].config.c_str(), res[i].exitCode, res[i].errors,
                            res[i].output.c_str());
                }
                fclose(fp);
                s_status = "BUILDRESULTS yazildi: " + f;
            } else s_status = "BUILDRESULTS yazilamadi: " + f;
        }
        else if (cmd == "buildcancel") { buildint::Cancel(); s_status = "BUILD-CANCELLED"; }
        else if (cmd == "buildmsb") {
            std::string m = buildint::DetectMSBuild(codegen::g_settings.vsYear);
            s_status = buildint::FakeMode() ? ("BUILDMSB FAKE " + m) : ("BUILDMSB " + m);
        }
        // ---- v8.3: DİYALOG Z-SIRASI test kancaları ----
        // ("Derleme Merkezi formun arkasında kalıyor, tıklanamıyor" düzeltmesi)
        else if (cmd == "buildz") {
            // buildz <out.txt> — Derleme Merkezi penceresi TASARIM FORMUNUN
            // ÜSTÜNDE mi? g.Windows dizisinde panel formdan SONRA gelmeli
            // (dizi sırası = çizim sırası = hit-test önceliği).
            // order=1 panel üstte (DOĞRU) / 0 panel arkada (HATA) / -2 pencere yok
            // Ayrıca form/panel/x64-radyo dikdörtgenlerini de yazar — örtüşme
            // analizi (radyo formun içinde mi?) test raporunda görünür kalır.
            std::string p; std::getline(iss, p); p = TrimA(p);
            ImGuiWindow* formW  = ImGui::FindWindowByName(canvas::FormWindowTitle());
            ImGuiWindow* buildW = ImGui::FindWindowByName(kDlgBuild);
            int order = -2;
            if (formW && buildW) {
                ImGuiContext& g = *GImGui;
                int fi = -1, bi = -1;
                for (int i = 0; i < g.Windows.Size; i++) {
                    if (g.Windows[i] == formW)  fi = i;
                    if (g.Windows[i] == buildW) bi = i;
                }
                order = (fi >= 0 && bi >= 0 && bi > fi) ? 1 : 0;
            }
            FILE* fp = fopen(p.c_str(), "wb");
            if (fp) {
                fprintf(fp, "order=%d form='%s' panel='%s'\n",
                        order, canvas::FormWindowTitle(), kDlgBuild);
                if (formW)  fprintf(fp, "formrect=%.0f,%.0f %.0fx%.0f\n",
                                    formW->Pos.x, formW->Pos.y, formW->Size.x, formW->Size.y);
                if (buildW) fprintf(fp, "panelrect=%.0f,%.0f %.0fx%.0f\n",
                                    buildW->Pos.x, buildW->Pos.y, buildW->Size.x, buildW->Size.y);
                if (s_x64RadioMin.x >= 0) fprintf(fp, "x64radio=%.0f,%.0f %.0fx%.0f\n",
                                    s_x64RadioMin.x, s_x64RadioMin.y,
                                    s_x64RadioMax.x - s_x64RadioMin.x, s_x64RadioMax.y - s_x64RadioMin.y);
                fclose(fp);
            }
            s_status = (order == 1) ? "BUILDZ-OK panel formun ustunde"
                                    : ("BUILDZ-FAIL order=" + std::to_string(order));
        }
        else if (cmd == "buildclick") {
            // buildclick — paneldeki x64 radyo düğmesinin GERÇEK çizim
            // dikdörtgenine Win32 mesaj kuyruğu üzerinden tıkla. x64 radyosu
            // tasarım formunun ÖRTÜŞTÜĞÜ bölgededir: z-sırası bozukken (v8.2)
            // bu tık FORM tarafından yutulurdu — test önce buildset 1 0 0 ile
            // bit'i x86 yapar; tıklamadan sonra x64'e dönmüşse tık panelE ULAŞMIŞTIR.
            if (s_x64RadioMin.x >= 0 && s_x64RadioMax.x > s_x64RadioMin.x) {
                int cx = (int)((s_x64RadioMin.x + s_x64RadioMax.x) * 0.5f);
                int cy = (int)((s_x64RadioMin.y + s_x64RadioMax.y) * 0.5f);
                Inject(0, WM_MOUSEMOVE, 0, MAKELPARAM(cx, cy));
                Inject(0, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(cx, cy));
                Inject(1, WM_LBUTTONUP, 0, MAKELPARAM(cx, cy));
                s_status = "buildclick x64radio";
            } else s_status = "buildclick: radyo konumu yok (panel acik mi?)";
        }
        else if (cmd == "buildsel") {
            // buildsel — panel seçim durumunu durum çubuğuna yaz
            // (buildclick'ten sonra: bit=x64 ise tıklama panelden geçti)
            char buf[96];
            snprintf(buf, sizeof buf, "BUILDSEL bit=%s cfg=%s dx=%s",
                     s_buildBit ? "x86" : "x64", s_buildCfg ? "Debug" : "Release",
                     BackendIdA((EditorBackend)codegen::g_settings.backend));
            s_status = buf;
        }
        else if (cmd == "quit") { PostQuitMessage(0); s_selftestActive = false; return; }
    }
    s_selftestActive = false;
}

// ---------------------------------------------------------------------------
//  v8.2 — DERLEME MERKEZİ (Derle / Toplu Derle / Mega Derle — MSBuild)
//  Kullanıcı talebi: "imgui editorde derle ye basınca = vs2019 da derleyebilme,
//  derleme biti (x64, x86) ve derleme tipi (release, debug) olacak, seçime göre
//  derleyecek, dx seçimi de olacak; toplu derle = x64 x32 release debug;
//  mega derle = tüm dx sürümlerinde tek tek hepsi + toplu."
// ---------------------------------------------------------------------------
// senkron geri çağrısı: kuyruk "needSync" dediğinde aktif proje O backend ile
// yeniden üretilir (mega derlemede DX geçişi burada olur; UI iş parçacığında)
static bool BuildSyncFn(int backend, std::string& err) {
    // ÖNEMLİ: UpdateProject senkron sırasında g_settings.backend'i PROJE KAYDI-
    // daki değerle yeniden yazar (v7.2 kimlik korunumu) → DX geçişinin kalıcı
    // olması için kaydı da güncelle (yoksa mega derlemede her grup DX11'e düşer).
    if (projmgr::ProjectEntry* ap = projmgr::ActiveProject()) ap->backend = backend;
    codegen::g_settings.backend = backend;      // bu DX ile üret
    std::string st;
    if (!projmgr::SyncActiveProject(&st, &err)) {
        err = err.empty() ? "senkron başarısız (aktif proje yok?)" : err;
        return false;
    }
    return true;
}

// aktif proje çözümü (yoksa en son kullanılan) — sln + proje adı
static bool BuildEnsureActive(std::string& sln, std::string& pn) {
    projmgr::ProjectEntry* ap = projmgr::ActiveProject();
    if (!ap && !projmgr::History().empty()) { projmgr::SetActive(0); ap = projmgr::ActiveProject(); }
    if (!ap) return false;
    if (ap->sln.empty() || !FileExistsA(ap->sln)) return false;
    sln = ap->sln;
    pn = ap->name.empty() ? codegen::g_settings.projectName : ap->name;
    return true;
}

// kuyruk başlatma ortak gövdesi
static void DoBuildStart(std::vector<buildint::BuildJob>&& jobs, const char* ne) {
    // ön koşul 1: proje
    std::string sln, pn;
    if (!BuildEnsureActive(sln, pn)) {
        // (BuildEnsureActive jobs'tan önce kontrol edilmeliydi — buraya yalnız
        //  proje VARKEN gelinir; güvenlik için tekrar)
        s_status = std::string("Derleme: ") + ne + " — önce proje oluşturun (Ctrl+Shift+N) veya Projelerim'den açın";
        s_buildInfo = s_status;
        return;
    }
    // ön koşul 2: MSBuild (fake mod hariç)
    buildint::SetYearHint(codegen::g_settings.vsYear);
    std::string msb = buildint::DetectMSBuild(codegen::g_settings.vsYear);
    if (msb.empty() && !buildint::FakeMode()) {
        s_status = "Derleme: MSBuild bulunamadı — VS2019 kurulu mu? (vswhere + klasör taraması)";
        s_buildInfo = s_status;
        s_buildOpen = true;
        return;
    }
    std::string err;
    if (buildint::Start(jobs, &err)) {
        s_buildRestoreBackend = codegen::g_settings.backend;   // bitince bu DX'e dön
        s_status = std::string(ne) + " başladı: " + std::to_string(jobs.size()) + " iş";
        s_buildInfo = s_status;
        s_buildOpen = true;
    } else {
        s_status = "Derleme başlatılamadı: " + err;
        s_buildInfo = s_status;
    }
}

static void DoBuildOne() {
    std::string sln, pn;
    if (!BuildEnsureActive(sln, pn)) {
        s_status = "Derleme: önce proje oluşturun (Ctrl+Shift+N) veya Projelerim'den açın";
        s_buildInfo = s_status;
        s_buildOpen = true;
        return;
    }
    DoBuildStart(buildint::MakeJobsSingle(sln, pn, codegen::g_settings.backend,
                                          s_buildBit == 0, s_buildCfg == 0,
                                          forms::ProjectDll()), "Derle");
}
static void DoBuildToplu() {
    std::string sln, pn;
    if (!BuildEnsureActive(sln, pn)) {
        s_status = "Toplu derleme: önce proje oluşturun (Ctrl+Shift+N) veya Projelerim'den açın";
        s_buildInfo = s_status;
        s_buildOpen = true;
        return;
    }
    DoBuildStart(buildint::MakeJobsToplu(sln, pn, codegen::g_settings.backend,
                                         forms::ProjectDll()), "Toplu Derle");
}
static void DoBuildMega() {
    std::string sln, pn;
    if (!BuildEnsureActive(sln, pn)) {
        s_status = "Mega derleme: önce proje oluşturun (Ctrl+Shift+N) veya Projelerim'den açın";
        s_buildInfo = s_status;
        s_buildOpen = true;
        return;
    }
    bool downgraded = false;
    auto jobs = buildint::MakeJobsMega(sln, pn, forms::ProjectDll(), &downgraded);
    DoBuildStart(std::move(jobs), "Mega Derle");
    // v8.4: çıktı klasör düzenini bilgi satırına yaz — kullanıcı hangi DLL'i
    // enjekte edeceğini panelde GÖRSÜN (klasörler iş listesinde de görünür)
    if (buildint::IsRunning()) {
        std::string slnDir = DirOfA(sln);
        while (!slnDir.empty() && (slnDir.back() == '\\' || slnDir.back() == '/')) slnDir.pop_back();
        s_buildInfo = forms::ProjectDll()
            ? ("Mega: 5 DX × (Release/Debug × x86/x64) = 20 DLL → " + slnDir +
               "\\Release\\dx8\\" + pn + ".dll ... " + slnDir + "\\Debug\\dx12\\" + pn +
               ".dll (x86'lar ana klasörde, x64'ler \\x64 altında — Metin2'ye x86'ları enjekte edin)")
            : ("Mega: 5 motor × (Release/Debug × x86/x64) = 20 EXE → " + slnDir +
               "\\Release\\dx9\\" + pn + ".exe ... " + slnDir + "\\Debug\\opengl3\\" + pn + ".exe");
        s_status = s_buildInfo;
    }
}

// ---------------------------------------------------------------------------
//  v8.2 — Derleme Merkezi penceresi
// ---------------------------------------------------------------------------
static void DrawBuildPanel(ImVec2 disp) {
    ImGui::SetNextWindowPos(ImVec2(disp.x * 0.5f - 390, disp.y * 0.5f - 270), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(780, 560), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(kDlgBuild, &s_buildOpen, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings))
        { ImGui::End(); return; }

    bool running = buildint::IsRunning();

    // ---- MSBuild bilgisi ----
    {
        static bool probed = false;
        static std::string msbPath;
        if (!probed) { msbPath = buildint::DetectMSBuild(codegen::g_settings.vsYear); probed = true; }
        if (ImGui::Button("Yenile")) { msbPath = buildint::DetectMSBuild(codegen::g_settings.vsYear, true); }
        ImGui::SameLine();
        if (buildint::FakeMode()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.8f, 0.3f, 1.0f));
            ImGui::TextUnformatted("TEST MODU (IMOD_FAKE_MSBUILD)");
            ImGui::PopStyleColor();
        } else if (msbPath.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.5f, 0.4f, 1.0f));
            ImGui::TextUnformatted("MSBuild BULUNAMADI — VS2019/VS2022 kurulu mu?");
            ImGui::PopStyleColor();
        } else {
            ImGui::Text("MSBuild (VS%d): %s", codegen::g_settings.vsYear, msbPath.c_str());
        }
    }

    // ---- proje bilgisi ----
    {
        projmgr::ProjectEntry* ap = projmgr::ActiveProject();
        if (!ap && !projmgr::History().empty()) { projmgr::SetActive(0); ap = projmgr::ActiveProject(); }
        if (ap) ImGui::Text("Proje: %s   |   Hedef: %s   |   Araç takımı: VS%d (%s)",
                            ap->name.c_str(), forms::ProjectDll() ? "DLL (enjeksiyon)" : "EXE (uygulama)",
                            codegen::g_settings.vsYear,
                            codegen::g_settings.vsYear == 2017 ? "v141" :
                            codegen::g_settings.vsYear == 2022 ? "v143" : "v142");
        else {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.6f, 0.3f, 1.0f));
            ImGui::TextUnformatted("AKTİF PROJE YOK — Ctrl+Shift+N ile oluşturun veya Projelerim'den açın");
            ImGui::PopStyleColor();
        }
    }

    ImGui::Separator();

    // ---- seçimler: bit + tip + dx ----
    ImGui::TextUnformatted("Derleme biti:");
    ImGui::SameLine();
    if (ImGui::RadioButton("x64 (64-bit)", s_buildBit == 0)) s_buildBit = 0;
    s_x64RadioMin = ImGui::GetItemRectMin();   // v8.3: buildclick test kancası
    s_x64RadioMax = ImGui::GetItemRectMax();
    ImGui::SameLine();
    if (ImGui::RadioButton("x86 / x32 (32-bit)", s_buildBit == 1)) s_buildBit = 1;
    ImGui::SameLine();
    ImGui::TextUnformatted("   Tip:");
    ImGui::SameLine();
    if (ImGui::RadioButton("Release", s_buildCfg == 0)) s_buildCfg = 0;
    ImGui::SameLine();
    if (ImGui::RadioButton("Debug", s_buildCfg == 1)) s_buildCfg = 1;

    bool dll = forms::ProjectDll();
    // v8.4: DLL hedefi → DX8 dahil 5 DirectX motoru (Metin2 = D3D8 oyunu);
    // EXE hedefi → klasik 5 (OpenGL 3'lü). DLL üretimi artık SEÇİLİ DX'i kullanır.
    ImGui::TextUnformatted(dll
        ? "DX (grafik motoru): DLL kendi pencerelerini seçili DX ile çizer —"
          " dx8 = Metin2 native (sahne kancası + kendi D3D8 çizimi)"
        : "DX (grafik motoru):");
    ImGui::SameLine();
    static const char* dllBes[] = { "DirectX 8", "DirectX 9", "DirectX 10", "DirectX 11", "DirectX 12" };
    static const int   dllVal[] = { (int)EditorBackend::DX8, (int)EditorBackend::DX9,
                                    (int)EditorBackend::DX10, (int)EditorBackend::DX11,
                                    (int)EditorBackend::DX12 };
    static const char* exeBes[] = { "DirectX 11", "DirectX 9", "DirectX 10", "DirectX 12", "OpenGL 3" };
    static const int   exeVal[] = { (int)EditorBackend::DX11, (int)EditorBackend::DX9,
                                    (int)EditorBackend::DX10, (int)EditorBackend::DX12,
                                    (int)EditorBackend::OPENGL3 };
    const char** bes = dll ? dllBes : exeBes;
    const int*    val = dll ? dllVal : exeVal;
    int sel = dll ? 3 /*DX11*/ : 0;                 // listede olmayan → DX11 görünür
    for (int i = 0; i < 5; i++) if (val[i] == codegen::g_settings.backend) sel = i;
    int newSel = sel;
    ImGui::SetNextItemWidth(220);
    if (ImGui::Combo("##builddx", &newSel, bes, 5) && newSel != sel)
        codegen::g_settings.backend = val[newSel];

    // ---- düğmeler ----
    {
        ImGui::BeginDisabled(running);
        if (ImGui::Button("DERLE", ImVec2(140, 34))) DoBuildOne();
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.34f, 0.18f, 0.95f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.48f, 0.26f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.28f, 0.62f, 0.34f, 1.0f));
        if (ImGui::Button("TOPLU DERLE  (4)", ImVec2(170, 34))) DoBuildToplu();
        ImGui::PopStyleColor(3);
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.30f, 0.14f, 0.42f, 0.95f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.44f, 0.22f, 0.62f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.58f, 0.32f, 0.80f, 1.0f));
        if (ImGui::Button("MEGA DERLE  (5 DX × 4)", ImVec2(200, 34))) DoBuildMega();
        ImGui::PopStyleColor(3);
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("DERLE      : seçili bit × tip × DX → 1 derleme\n"
                              "TOPLU DERLE: seçili DX → x64/x86 × Release/Debug (4 derleme)\n"
                              "MEGA DERLE : TÜM DX'ler KENDİ KLASÖRÜNE (v8.4) — 5 DX × (Release/Debug × x86/x64) = 20 derleme\n"
                              "             DLL : dx8, dx9, dx10, dx11, dx12   →  \\Release\\dx8\\Ad.dll ... \\Debug\\dx12\\Ad.dll\n"
                              "                   (x86 = ana klasör — Metin2 enjeksiyonu; x64 = \\x64 alt klasörü)\n"
                              "             EXE : dx9, dx10, dx11, dx12, opengl3 → aynı klasör düzeni (.exe)\n"
                              "             (her DX için proje yeniden üretilir — needSync)");
        if (running) {
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.16f, 0.14f, 0.95f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.72f, 0.22f, 0.18f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.88f, 0.28f, 0.22f, 1.0f));
            if (ImGui::Button("İPTAL", ImVec2(90, 34))) { buildint::Cancel(); s_status = "Derleme iptal edildi"; }
            ImGui::PopStyleColor(3);
        }
    }

    // ---- ilerleme ----
    {
        float pr = buildint::Progress();
        ImGui::ProgressBar(pr, ImVec2(-1, 18), "");
        std::string sl = buildint::StatusLine();
        if (!sl.empty()) {
            bool okAll = buildint::FailCount() == 0;
            ImGui::PushStyleColor(ImGuiCol_Text, running ? ImVec4(0.85f, 0.85f, 0.45f, 1.0f)
                                      : (okAll ? ImVec4(0.45f, 0.9f, 0.55f, 1.0f)
                                               : ImVec4(1.0f, 0.5f, 0.4f, 1.0f)));
            ImGui::TextUnformatted(sl.c_str());
            ImGui::PopStyleColor();
        }
        if (!s_buildInfo.empty() && !running) {
            ImGui::TextWrapped("%s", s_buildInfo.c_str());
        }
    }

    ImGui::Separator();

    // ---- iş listesi ----
    {
        auto& jobs = buildint::Jobs();
        auto& res  = buildint::Results();
        if (!jobs.empty()) {
            if (ImGui::BeginChild("##buildjobs", ImVec2(-1, 150), ImGuiChildFlags_Borders)) {
            for (size_t i = 0; i < jobs.size(); i++) {
                const char* mark = "[ ]";
                ImVec4 col(0.6f, 0.6f, 0.6f, 1.0f);
                if (i < res.size()) {
                    switch (res[i].status) {
                    case buildint::JobStatus::Ok:         mark = "[OK]";     col = ImVec4(0.45f, 0.9f, 0.55f, 1.0f); break;
                    case buildint::JobStatus::Failed:     mark = "[HATA]";   col = ImVec4(1.0f, 0.45f, 0.4f, 1.0f); break;
                    case buildint::JobStatus::SyncFailed: mark = "[SENK]";   col = ImVec4(1.0f, 0.6f, 0.3f, 1.0f); break;
                    case buildint::JobStatus::Cancelled:  mark = "[İPT]";    col = ImVec4(0.8f, 0.7f, 0.4f, 1.0f); break;
                    case buildint::JobStatus::Running:    mark = "[..]";     col = ImVec4(0.9f, 0.9f, 0.4f, 1.0f); break;
                    default: break;
                    }
                }
                ImGui::PushStyleColor(ImGuiCol_Text, col);
                ImGui::Text("%s %2d/%2d  %-18s", mark, (int)i + 1, (int)jobs.size(),
                            buildint::JobLabel(jobs[i]).c_str());
                ImGui::PopStyleColor();
                if (i < res.size() && res[i].status != buildint::JobStatus::Pending) {
                    ImGui::SameLine();
                    ImGui::Text(" %4.1fs  hata:%d uyarı:%d  %s",
                                res[i].seconds, res[i].errors, res[i].warnings,
                                res[i].output.empty() ? "(çıktı bulunamadı)" : res[i].output.c_str());
                }
            }
            if (running) ImGui::SetScrollHereY(1.0f);
            }
            ImGui::EndChild();
        }
    }

    // ---- canlı log ----
    {
        ImGui::TextUnformatted("Derleme çıktısı (canlı):");
        if (ImGui::BeginChild("##buildlog", ImVec2(-1, 130), ImGuiChildFlags_Borders)) {
            std::string t = buildint::LogTail();
            if (t.empty()) ImGui::TextUnformatted("(henüz çıktı yok)");
            else {
                ImGui::TextUnformatted(t.c_str());
                ImGui::SetScrollHereY(1.0f);
            }
        }
        ImGui::EndChild();
    }

    // ---- alt eylemler ----
    {
        if (ImGui::Button("Çıktı Klasörünü Aç")) {
            std::string sln, pn;
            if (BuildEnsureActive(sln, pn))
                ShellExecuteW(nullptr, L"open", Utf8ToWideStr(DirOfA(sln)).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
        ImGui::SameLine();
        if (ImGui::Button("Log Klasörünü Aç")) {
            std::string sln, pn;
            if (BuildEnsureActive(sln, pn))
                ShellExecuteW(nullptr, L"open", Utf8ToWideStr(JoinPathA(DirOfA(sln), "build_logs")).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(running);
        if (ImGui::Button("Sonucu Temizle")) {
            buildint::Clear();
            s_buildInfo.clear();
        }
        ImGui::EndDisabled();
    }
    ImGui::End();
}

// ---------------------------------------------------------------------------
//  ana çizim
void Draw(EditorState* es, ImGuiIO& io) {
    s_selftestEs = es;   // v7.2: welcome kancası selftest'ten erişsin
    // selftest yükle
    if (!s_selftestPath.empty() && !s_selftestActive && s_selftestLines.empty()) {
        std::string txt;
        if (ReadFileTextA(s_selftestPath, txt)) {
            std::istringstream iss(txt);
            std::string l;
            while (std::getline(iss, l)) s_selftestLines.push_back(l);
            s_selftestActive = true;
            g_statusText = "SELFTEST AKT\304\260F";
        }
        s_selftestPath.clear();
    }
    // pending open
    if (!s_pendingOpen.empty()) {
        if (forms::LoadProject(s_pendingOpen)) es->welcome = 0;
        s_pendingOpen.clear();
    }

    if (es && es->welcome) { DrawWelcome(es, io); return; }

    // kare başındaki popup durumu — HandleShortcuts yarış koruması için
    s_popupAtFrameStart = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);

    // v7.1 — OTOMATİK SENKRON MOTORU: tasarım değişti + durdu → aktif projeye yaz
    // ("button ekledim, VS projesinde yoktu" köküne çözüm: her değişiklik akar)
    projmgr::AutoSyncTick(ImGui::GetTime(), g_modelDirty);
    // v7.2 — OTURUM KAYDI: aktif proje yokken tasarım %APPDATA%'ya yazılır
    // ("imgui editör formu kaydetmiyor galiba" — çökme/yanlış tık olsa bile
    // tasarım kurtarılabilir: welcome → 4) Son oturumu geri yükle)
    projmgr::SessionAutosaveTick(ImGui::GetTime(), g_modelDirty);

    SelftestStep();
    s_selftestFrame++;

    // v8.2 — DERLEME MERKEZİ: senkron bağla + kuyruğu ilerlet + bitişi yakala
    static bool s_buildSyncBound = false;
    if (!s_buildSyncBound) { buildint::SetSyncFn(BuildSyncFn); s_buildSyncBound = true; }
    buildint::Tick();
    {
        bool brunning = buildint::IsRunning();
        if (s_buildWasRunning && !brunning) {
            std::string sl = buildint::StatusLine();
            s_status = sl.empty() ? "Derleme kuyruğu bitti" : sl;
            // mega derleme: kullanıcının DX'ine dön + projeyi o DX ile tazele
            if (s_buildRestoreBackend >= 0) {
                if (projmgr::ProjectEntry* ap = projmgr::ActiveProject())
                    ap->backend = s_buildRestoreBackend;
                codegen::g_settings.backend = s_buildRestoreBackend;
                std::string st, err;
                projmgr::SyncActiveProject(&st, &err);
                s_buildRestoreBackend = -1;
            }
        }
        s_buildWasRunning = brunning;
    }

    // ---- menü çubuğu ----
    if (ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu("Dosya")) {
            if (ImGui::MenuItem("Yeni Proje", "Ctrl+N")) DoNewProject();
            if (ImGui::MenuItem("A\303\247...", "Ctrl+O")) DoOpen();
            if (ImGui::MenuItem("Kaydet", "Ctrl+S")) DoSave(false);
            if (ImGui::MenuItem("Farkl\304\261 Kaydet...")) DoSave(true);
            if (ImGui::MenuItem("Klas\303\266r Projesi Kaydet (Forms.info)")) DoSaveFolder();
            ImGui::Separator();
            if (ImGui::MenuItem("\303\207\304\261k\305\237\304\261\305\237")) PostQuitMessage(0);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Proje")) {
            if (ImGui::MenuItem("Yeni Proje Olustur (VS2019)...", "Ctrl+Shift+N")) s_newProjOpen = true;
            if (ImGui::MenuItem("Projelerim — Gecmis...", "Ctrl+Shift+P")) s_projectsOpen = true;
            ImGui::Separator();
            if (ImGui::MenuItem("Tasarimi Projeye Yaz (F7)")) {
                // v7.1: AKTİF projeye yaz (yoksa en son projeye)
                projmgr::ProjectEntry* ap = projmgr::ActiveProject();
                if (!ap && !projmgr::History().empty()) { projmgr::SetActive(0); ap = projmgr::ActiveProject(); }
                if (ap) {
                    std::string st, err;
                    if (projmgr::SyncActiveProject(&st, &err)) s_status = "Senkron OK: " + st;
                    else s_status = "Yazilamadi: " + err;
                } else s_status = "Once 'Yeni Proje Olustur' ile bir proje yarat";
            }
            ImGui::Separator();
            ImGui::Separator();
            if (ImGui::MenuItem("Derleme Merkezi (F8)", "Derle / Toplu / Mega")) s_buildOpen = true;
            ImGui::Separator();
            if (ImGui::MenuItem("ImGui SDK Klasorunu Ac (%APPDATA%\\imgui_sdk)")) sdkint::OpenSdkFolder();
            if (ImGui::MenuItem("ImGui SDK'yi Kur / Yenile")) {
                std::string e;
                int n = sdkint::InstallFromEditor(&e);
                s_status = n >= 0 ? ("SDK kuruldu: " + std::to_string(n) + " dosya — " + sdkint::SdkRoot())
                                  : ("SDK kurulamadi: " + e);
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("D\303\274zen")) {
            ImGui::BeginDisabled(!g_model.CanUndo());
            if (ImGui::MenuItem("Geri Al", "Ctrl+Z")) g_model.Undo();
            ImGui::EndDisabled();
            ImGui::BeginDisabled(!g_model.CanRedo());
            if (ImGui::MenuItem("Yinele", "Ctrl+Y")) g_model.Redo();
            ImGui::EndDisabled();
            ImGui::Separator();
            if (ImGui::MenuItem("Sil", "Del")) { if (!g_model.selList.empty()) { g_model.PushUndo(); g_model.DeleteList(g_model.ValidSelection()); } }
            ImGui::BeginDisabled(g_model.selList.empty());
            if (ImGui::MenuItem("\303\226ne Getir")) g_model.BringToFront(g_model.Primary());
            if (ImGui::MenuItem("Arkaya G\303\266nder")) g_model.SendToBack(g_model.Primary());
            ImGui::EndDisabled();
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("G\303\266r\303\274n\303\274m")) {
            if (ImGui::MenuItem("Izgara", nullptr, g_gridVisible)) g_gridVisible = !g_gridVisible;
            if (ImGui::MenuItem("Snap (8px)", nullptr, g_snapEnabled)) g_snapEnabled = !g_snapEnabled;
            ImGui::Separator();
            // 6. TUR: "Etiketleri Gizle" — textbox'ın yanındaki "Yazı", checkbox'ın
            // "Seçenek"... yan metinleri kapatır/açar. Canvas VE üretilen kod aynı
            // şeyi yapar (WYSIWYG). \"##ad\" kimliği kalır → ID çakışması yok.
            if (ImGui::MenuItem("Nesne Etiketleri (yan metinler)", nullptr, !g_hideLabels)) {
                g_hideLabels = !g_hideLabels;
                s_status = g_hideLabels
                    ? "Etiketler G\304\260ZL\304\260 — nesnelerin yan\304\261ndaki metinler kapal\304\261 (canvas + \303\274retim)"
                    : "Etiketler G\303\226R\303\234N\303\234R — yan metinler geri geldi";
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Kod Gezgini", nullptr, g_showCodetree)) g_showCodetree = !g_showCodetree;
            if (ImGui::MenuItem("Ara\303\247 Kutusu", nullptr, g_showToolbox)) g_showToolbox = !g_showToolbox;
            if (ImGui::MenuItem("Formlar", nullptr, g_showForms)) g_showForms = !g_showForms;
            if (ImGui::MenuItem("\303\226zellikler/Olaylar", nullptr, g_showProps)) g_showProps = !g_showProps;
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("\303\234retim")) {
            if (ImGui::MenuItem("Kod \303\234ret...", "F6")) s_genDialog = true;
            ImGui::MenuItem("D3D S\303\274r\303\274m\303\274 se\303\247im diyalo\304\237u", nullptr, false);
            ImGui::Separator();
            ImGui::Text("Aktif motor: %s | \303\234retim: %s",
                        BackendNameA((EditorBackend)(es ? es->editorBackend : 0)),
                        BackendNameA((EditorBackend)codegen::g_settings.backend));
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Tema")) {
            for (auto& t : theme::List())
                if (ImGui::MenuItem(t.name, nullptr, s_editorTheme == t.id)) {
                    s_editorTheme = t.id;
                    theme::Apply(t.id);
                    theme::ApplyChrome();   // 5. tur: her temada editör vurguları nötr gri (mavi şikayeti)
                    s_status = std::string("Edit\303\266r temas\304\261: ") + t.name + " (vurgular n\303\266tr gri — \303\274retim temas\304\261 canvas'ta WYSIWYG)";
                }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Yard\304\261m")) {
            if (ImGui::MenuItem("Hakk\304\261nda")) s_aboutOpen = true;
            ImGui::EndMenu();
        }
        ImGui::EndMainMenuBar();
    }

    // ---- araç çubuğu ----
    {
        ImGui::SetNextWindowPos(ImVec2(0, ImGui::GetFrameHeight()));
        ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x, 30));
        ImGui::Begin("##tb", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar);
        if (ToolbarButton("Yeni", "Yeni proje")) DoNewProject();
        ImGui::SameLine();
        if (ToolbarButton("A\303\247", "Proje a\303\247 (Ctrl+O)")) DoOpen();
        ImGui::SameLine();
        if (ToolbarButton("Kaydet", "Kaydet (Ctrl+S)")) DoSave(false);
        ToolbarSep();
        if (ToolbarButton("Geri", "Geri al (Ctrl+Z)", g_model.CanUndo())) g_model.Undo();
        ImGui::SameLine();
        if (ToolbarButton("\304\260leri", "Yinele (Ctrl+Y)", g_model.CanRedo())) g_model.Redo();
        ToolbarSep();
        if (ToolbarButton("Sil", "Sil (Del)", !g_model.selList.empty())) { g_model.PushUndo(); g_model.DeleteList(g_model.ValidSelection()); }
        ToolbarSep();
        if (ToolbarButton("\303\234ret", "Kod \303\234ret (F6)")) s_genDialog = true;
        ImGui::SameLine();
        if (ToolbarButton("Derle", "Derleme Merkezi (F8) \xe2\x80\x94 VS2019 MSBuild: bit (x64/x86) x tip (Release/Debug) x DX; Toplu = 4'l\xc3\xbc, Mega = t\xc3\xbcm DX'ler")) s_buildOpen = true;
        ToolbarSep();
        if (ToolbarButton("Projelerim", "Projelerim — gecmis (Ctrl+Shift+P)")) s_projectsOpen = true;
        ImGui::SameLine();
        if (ToolbarButton("Yeni Proje", "Yeni VS2019 C++ projesi olustur (Ctrl+Shift+N)")) s_newProjOpen = true;
        ToolbarSep();
        // 6. TUR: tek tıkla "Yazı/Seçenek" yan-metinlerini aç/kapa (en sık kullanılan
        // ayarlardan biri — menüden aramak istemeyen için araç çubuğunda da var).
        {
            // aktif = etiketler G\303\226R\303\234N\303\234R (d\303\274\305\237me) — kapat\304\261nca turuncu vurgu
            // v7.2 \303\207\303\226KME D\303\234ZELTMES\304\260 ("etiketleri kapat'a bas\304\261nca \303\247\303\266k\303\274yor"):
            // eski kod d\303\274\304\237me TIKLANINCA g_hideLabels'i DE\304\236\304\260\305\236T\304\260R\304\260YORDU ve
            // PopStyleColor ko\305\237ulu (!g_hideLabels) yanl\304\261\305\237 hale d\303\274\305\231\303\274yordu → 3 renk
            // y\304\261\304\237\304\261n ASLA bo\305\237alt\304\261lm\304\261yordu → ImGui stil y\304\261\304\237\304\261n dengesizli\304\237i
            // → \303\247\303\266kme. Art\304\261k push karar\304\261 d\303\274\304\237meden \303\226NCE al\304\261n\304\261r ve pop KO\305\236ULSUZ \303\247a\304\237r\304\261l\304\261r.
            bool pushed = !g_hideLabels;
            if (pushed) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.20f, 0.22f, 0.9f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.28f, 0.28f, 0.30f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.34f, 0.34f, 0.36f, 1.0f));
            }
            if (ImGui::Button(g_hideLabels ? "Etiketler: G\304\260ZL\304\260" : "Etiketler: A\303\207IK")) {
                g_hideLabels = !g_hideLabels;
                s_status = g_hideLabels ? "Etiketler gizlendi (yan metinler kapal\304\261)" : "Etiketler a\303\247\304\261k";
            }
            if (pushed) ImGui::PopStyleColor(3);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Nesnelerin yan\304\261ndaki metinler (\"Yaz\304\261\", \"Se\303\247enek\"...) — kapat\304\261nca canvas VE \303\274retilen kod etiketsiz \303\247izer");
        }
        ImGui::SameLine();
        // v7.5 — "Panel: VAR/YOK" (kullanıcı düzeltmesi — v7.4'te anlam tersdi):
        //   VAR (varsayılan, klasik) : formlar 'IMOD — Uygulama' PANELİ içinde
        //                              YÜZEN pencerelerdir — paneli Windows
        //                              çerçevesinden, formu panel İÇİNDE sürüklersin
        //   YOK : çerçeve YOK — form KENDİ ImGui penceresiyle masaüstünde açılır
        //         (tasarım boyutunda); başlık çubuğundan ekranda istediğin gibi
        //         sürüklenir (WS_POPUP + WM_NCHITTEST + X düğmesi)
        {
            bool dllMode = forms::ProjectDll();   // v7.8: DLL'de panel ANLAMLIDIR (VAR = oyun penceresinin içi)
            bool panelOn = forms::PanelApp();     // v7.5: VAR = konak pencere (YOK = özel mod, vurgulu)
            bool scene  = forms::PanelScene();    // v8.0: SCENE = formlar OYUNUN SAHNESİNDE (yalnız DLL'de)
            int  pstate = (dllMode && scene) ? 2 : (panelOn ? 1 : 0);   // 0=YOK 1=VAR 2=SCENE
            if (pstate != 1) {   // YOK turuncu, SCENE mor
                if (pstate == 0) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.34f, 0.26f, 0.12f, 0.95f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.48f, 0.36f, 0.16f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.62f, 0.48f, 0.22f, 1.0f));
                } else {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.30f, 0.14f, 0.42f, 0.95f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.44f, 0.22f, 0.62f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.58f, 0.32f, 0.80f, 1.0f));
                }
            }
            if (ImGui::Button(pstate == 2 ? "Panel: SCENE" : (panelOn ? "Panel: VAR" : "Panel: YOK"))) {
                // v8.0: DLL'de \303\274\303\247 durum d\303\266ng\303\274s\303\274: VAR \342\206\222 YOK \342\206\222 SCENE \342\206\222 VAR
                // EXE'de SCENE yok (oyun s\303\274reci olmad\304\261\304\237\304\261 i\303\247in anlams\304\261z) \342\200\224 VAR \342\206\224 YOK (v7.5 davran\304\261\305\237\304\261)
                if (dllMode) {
                    if (pstate == 1)      forms::SetPanelApp(false);            // VAR  \342\206\222 YOK
                    else if (pstate == 0) forms::SetPanelScene(true);            // YOK  \342\206\222 SCENE
                    else { forms::SetPanelScene(false); forms::SetPanelApp(true); }   // SCENE \342\206\222 VAR
                } else {
                    forms::SetPanelApp(!panelOn);
                }
                g_modelDirty = true;      // otomatik senkron dllmain.cpp + Form render'lar\304\261 yenilensin
                if (dllMode)
                    s_status = (forms::PanelScene())
                        ? "Panel: SCENE \342\200\224 v8.1: formlar OYUNUN SAHNES\304\260NDE \303\247izilir (lpd3d gibi): grafik API'si tespit edilir (exe importu = kesin kan\304\261t), cihaz i\305\237aret\303\247isi exe-desen taramas\304\261yla bulunur, EndScene vtable kancas\304\261 kurulur; formlar oyunun KEND\304\260 cihaz\304\261nda render edilir (GfxApiFinder v1.4 + mt2hook v2.4 k\304\261rm\304\261z\304\261 kutu tekni\304\237i) \342\200\224 F9: \303\247al\304\261\305\237ma an\304\261nda YOK'a ge\303\247ilir (sahne \342\206\224 ba\304\237\304\261ms\304\261z pencereler)"
                        : (forms::PanelApp()
                           ? "Panel: VAR \342\200\224 DLL: formlar OYUN penceresinin i\303\247inde a\303\247\304\261l\304\261r; DI\305\236INA \303\207IKAMAZ, oyunla birlikte hareket eder (ek panel penceresi YOK) \342\200\224 F9: \303\247al\304\261\305\237ma an\304\261nda YOK'a ge\303\247ilir"
                           : "Panel: YOK \342\200\224 DLL: HER FORM ba\304\237\304\261ms\304\261z pencerede; oyun penceresinin DI\305\236INA da s\303\274r\303\274klenebilir \342\200\224 F9: \303\247al\304\261\305\237ma an\304\261nda VAR'a ge\303\247ilir; SCENE'ye ge\303\247mek i\303\247in bir kez daha bas\304\261n (v8.1)");
                else
                    s_status = forms::PanelApp()
                        ? "Panel: VAR \342\200\224 formlar 'IMOD \342\200\224 Uygulama' paneli i\303\247inde y\303\274zen pencereler (klasik mod)"
                        : "Panel: YOK \342\200\224 HER FORM kendi \303\247er\303\247evesiz penceresiyle masa\303\274st\303\274nde: ShowForm YEN\304\260 pencere a\303\247ar, k\303\274\303\247\303\274k X formu TAM kapat\304\261r";
            }
            if (pstate != 1) ImGui::PopStyleColor(3);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip(dllMode
                    ? "DLL modu (v7.8 + v8.1):\nVAR = formlar KONA\304\236IN (oyun) penceresinin \304\260\303\207\304\260NDE a\303\247\304\261l\304\261r (d\304\261\305\237ar\304\261 \303\247\304\261kamaz, ek panel YOK)\nYOK = HER FORM ba\304\237\304\261ms\304\261z pencerede (oyun penceresinin d\304\261\305\237\304\261na da s\303\274r\303\274klenebilir)\nSCENE (v8.1) = formlar OYUNUN SAHNES\304\260NDE \303\247izilir \342\200\224 lpd3d gibi:\n  \342\200\242 grafik API tespiti: y\303\274kl\303\274 DLL'ler + OYUN EXE \304\260\303\207\304\260M TABLOSU (statik import = KES\304\260N kan\304\261t \342\200\224 GfxApiFinder v1.4 y\303\266ntemi)\n  \342\200\242 cihaz i\305\237aret\303\247isi: exe'nin yaz\304\261labilir b\303\266lgeleri taran\304\261r (exe-desen),\n    [exe+0x...] = IDirect3DDevice8/9* yolu bulunur (mt2hook v2.4 otomatik bulucu)\n  \342\200\242 EndScene vtable kancas\304\261 kurulur (kendini onar\304\261r) ve formlar oyunun\n    KEND\304\260 cihaz\304\261nda/sahnesinde \303\247izilir (mt2hook k\304\261rm\304\261z\304\261 kutu tekni\304\237inin ImGui'li hali)\n  \342\200\242 girdi: oyun penceresi alt s\304\261n\304\261flan\304\261r (fare/klavye ImGui'ye akar)\n  \342\200\242 D3D8 ve D3D9 oyunlar (Metin2 = D3D8) desteklidir\nF9 = \303\247al\304\261\305\237ma an\304\261nda ge\303\247i\305\237: SCENE \342\206\224 YOK (sahne \342\206\224 ba\304\237\304\261ms\304\261z pencereler)\nINSERT = men\303\274y\303\274 gizle/geri a\303\247 (her modda)\nAyar Forms.info'da saklan\304\261r \342\200\224 projeye \303\266zg\303\274nd\303\274r (PanelScene anahtar\304\261)"
                    : "VAR = 'IMOD \342\200\224 Uygulama' paneli i\303\247inde y\303\274zen formlar (klasik mod)\nYOK = HER FORM kendi \303\247er\303\247evesiz penceresiyle masa\303\274st\303\274nde:\n  \342\200\242 ShowForm(\"Form2\") \342\206\222 Form2 YEN\304\260 pencere olarak a\303\247\304\261l\304\261r (Form1 a\303\247\304\261k kal\304\261r, boyutlar kar\304\261\305\237maz)\n  \342\200\242 Ba\305\237l\304\261k \303\247ubu\304\237undan serbest s\303\274r\303\274klenir, kenarlardan boyutlan\304\261r\n  \342\200\242 K\303\274\303\247\303\274k X d\303\274\304\237mesi formu TAM kapat\304\261r (CloseForm); t\303\274m\303\274 kapan\304\261nca uygulama biter\n(EXE'de SCENE yok \342\200\224 sahne y\303\274klemesi yaln\304\261z ENJEKS\304\260YON DLL'inde anlaml\304\261d\304\261r)\nAyar Forms.info'da saklan\304\261r \342\200\224 projeye \303\266zg\303\274nd\303\274r");
        }
        ImGui::SameLine();
        // v7.7 \342\200\224 "Proje: EXE / DLL" \303\274retim hedefi (tek t\304\261kla DLL):
        //   EXE (varsay\304\261lan) : normal uygulama (wWinMain)
        //   DLL              : ENJEKS\304\260YON modu \342\200\224 DllMain + i\305\237 par\303\247ac\304\261\304\237\304\261;
        //                       Panel: YOK \342\200\224 formlar BA\304\236IMSIZ pencerelerde (d\304\261\305\237ar\304\261 da s\303\274r\303\274klenebilir);
        //                       Panel: VAR \342\200\224 formlar OYUN penceresinin \304\260\303\247inde (d\304\261\305\237ar\304\261 \303\247\304\261kamaz; v7.8).
        //                       INSERT = men\303\274y\303\274 a\303\247/kapa; i\305\237lem ASLA kapat\304\261lmaz.
        {
            bool dll = forms::ProjectDll();
            if (dll) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.34f, 0.18f, 0.95f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.48f, 0.26f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.28f, 0.62f, 0.34f, 1.0f));
            }
            if (ImGui::Button(dll ? "Proje: DLL" : "Proje: EXE")) {
                forms::SetProjectDll(!dll);
                g_modelDirty = true;      // otomatik senkron ana dosyay\304\261 (dllmain.cpp/main.cpp) yenilesin
                s_status = forms::ProjectDll()
                    ? "Proje: DLL \342\200\224 ENJEKS\304\260YON modu: DllMain + i\305\237 par\303\247ac\304\261\304\237\304\261; her form kendi \303\247er\303\247evesiz penceresiyle a\303\247\304\261l\304\261r, INSERT ile a\303\247/kapa; i\305\237lem ASLA kapat\304\261lmaz"
                    : "Proje: EXE \342\200\224 normal uygulama (wWinMain)";
            }
            if (dll) ImGui::PopStyleColor(3);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("EXE = normal uygulama (wWinMain)\nDLL = ENJEKS\304\260YON modu:\n  \342\200\242 DllMain + i\305\237 par\303\247ac\304\261\304\237\304\261 \342\200\224 LoadLibrary/inject an\304\261nda men\303\274 a\303\247\304\261l\304\261r\n  \342\200\242 Panel: YOK \342\200\224 HER FORM kendi \303\247er\303\247evesiz penceresiyle BA\304\236IMSIZ \342\200\224 oyun\n    penceresinin DI\305\236INA da s\303\274r\303\274klenebilir\n  \342\200\242 Panel: VAR (v7.8) \342\200\224 formlar OYUN PENCERES\304\260N\304\260N \304\260\303\207\304\260NDE \342\200\224 DI\305\236INA\n    \303\207IKAMAZ, oyunla birlikte hareket eder (ek panel penceresi yok)\n  \342\200\242 INSERT tu\305\237u: men\303\274y\303\274 gizle/geri a\303\247 (t\303\274m\303\274 kapal\304\261yken thread bekler \342\200\224 i\305\237lem kapanmaz)\n  \342\200\242 F9 tu\305\237u (v7.9): Panel VAR \342\206\224 YOK \303\247al\304\261\305\237ma an\304\261nda ge\303\247i\305\237 (yaln\304\261z DLL'de; imod_mode() ile de)\n  \342\200\242 Panel: SCENE (v8.1): formlar OYUNUN SAHNES\304\260NDE \342\200\224 lpd3d gibi cihaz i\305\237aret\303\247isi\n    bulunur (exe importu + exe-desen taramas\304\261), EndScene kancas\304\261yla oyunun KEND\304\260\n    cihaz\304\261nda \303\247izilir (D3D8/D3D9; Metin2 = D3D8) \342\200\224 k\304\261rm\304\261z\304\261 kutu tekni\304\237i (mt2hook v2.4)\n  \342\200\242 Elle kontrol: imod_start() / imod_stop() / imod_toggle() (GetProcAddress)\n  \342\200\242 v8.4: DLL \303\274retimi SE\303\207\304\260L\304\260 DX ile (dx8/dx9/dx10/dx11/dx12) \342\200\224 dx8 = Metin2 native:\n    kendi D3D8 \303\247izeri (d3d8.dll dinamik) + sahne kancas\304\261; MEGA her DX'i kendi klas\303\266r\303\274ne derler\n  \342\200\242 fonts/ klas\303\266r\303\274n\303\274 DLL'in yan\304\261na kopyalay\304\261n\nPanel: VAR/YOK ayar\304\261 DLL'de de ge\303\247erlidir (v7.8)\nAyar Forms.info'da saklan\304\261r \342\200\224 projeye \303\266zg\303\274nd\303\274r");
        }
        ToolbarSep();
        ImGui::Text("%s | %s | motor: %s | \303\274retim: %s",
                    forms::Active() ? forms::Active()->name.c_str() : "-",
                    g_model.selList.size() > 1 ? (std::to_string(g_model.selList.size()) + " nesne").c_str() : (g_model.Primary() ? g_model.Primary()->name.c_str() : (g_model.formSelected ? "form" : "-")),
                    BackendNameA((EditorBackend)(es ? es->editorBackend : 0)),
                    BackendNameA((EditorBackend)codegen::g_settings.backend));
        ImGui::End();
    }

    // ---- yerleşim ----
    float menuH = ImGui::GetFrameHeight() + 30.0f + 6.0f;
    float statusH = STATUSBAR_H;
    float leftW = (g_showCodetree || g_showToolbox) ? ImMax(CODETREE_W, TOOLBOX_W) : 0;
    float rightW = g_showProps ? PROPS_W : 0;
    float bodyX0 = leftW + (leftW ? SPLIT_W : 0);
    float bodyX1 = io.DisplaySize.x - (rightW ? rightW + SPLIT_W : 0);
    float bodyY0 = menuH;
    float bodyY1 = io.DisplaySize.y - statusH;

    // sol sütun
    if (leftW > 0) {
        float ctH = g_showCodetree ? (bodyY1 - bodyY0) * 0.5f - SPLIT_W / 2 : 0;
        if (g_showCodetree && ctH > 40) DrawCodetree(ImVec2(0, bodyY0), ImVec2(leftW, bodyY0 + ctH));
        if (g_showToolbox) DrawToolbox(ImVec2(0, g_showCodetree ? bodyY0 + ctH + SPLIT_W : bodyY0), ImVec2(leftW, bodyY1));
    }
    // sağ sütun
    if (g_showForms) {
        DrawFormList(ImVec2(bodyX1, bodyY0), ImVec2(io.DisplaySize.x, bodyY0 + FORMLIST_H));
        if (g_showProps) DrawPropsPanel(ImVec2(bodyX1, bodyY0 + FORMLIST_H + SPLIT_W), ImVec2(io.DisplaySize.x, bodyY1));
    } else if (g_showProps) {
        DrawPropsPanel(ImVec2(bodyX1, bodyY0), ImVec2(io.DisplaySize.x, bodyY1));
    }

    // merkez: canvas
    canvas::Draw(ImVec2(bodyX0, bodyY0), ImVec2(bodyX1, bodyY1));

    // ---- durum çubuğu ----
    {
        ImGui::SetNextWindowPos(ImVec2(0, io.DisplaySize.y - statusH));
        ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x, statusH));
        ImGui::Begin("##status", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar);
        // v7.1 — senkron göstergesi (aktif proje varsa): renkli etiket + ayrıntı
        std::string sync = projmgr::SyncStatusText();
        if (!sync.empty()) {
            bool ok = sync.find("[OK]") != std::string::npos;   // son senkron başarılı mı
            ImGui::PushStyleColor(ImGuiCol_Text, ok ? IM_COL32(110, 220, 130, 255) : IM_COL32(240, 170, 90, 255));
            ImGui::TextUnformatted(sync.c_str());
            ImGui::PopStyleColor();
            ImGui::SameLine(); ImGui::TextUnformatted("|"); ImGui::SameLine();
        }
        ImGui::Text("%s   |   %s   |   ızgara:%s snap:%s   |   %d kare",
                    s_status.c_str(),
                    g_modelDirty ? "KAYDED\304\260LMED\304\260\305\236" : "temiz",
                    g_gridVisible ? "a\303\247\304\261k" : "kapal\304\261",
                    g_snapEnabled ? "8px" : "kapal\304\261",
                    s_selftestFrame);
        ImGui::End();
    }

    // diyaloglar
    if (s_genDialog) DrawGenDialog();
    if (s_buildOpen) DrawBuildPanel(io.DisplaySize);   // v8.2: Derleme Merkezi
    if (s_newProjOpen) DrawNewProjectDialog(es);
    if (s_projectsOpen) DrawProjectsDialog(es);
    if (s_aboutOpen) {
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f - 260, io.DisplaySize.y * 0.5f - 140), ImGuiCond_FirstUseEver);
        ImGui::Begin(kDlgAbout, &s_aboutOpen, ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextUnformatted("IMGUI GOD SSS TIER v1.0");
        ImGui::TextUnformatted("M2GodWin32 Faz 2.13 evreninin ImGui d\303\266n\303\274\305\237\303\274m\303\274.");
        ImGui::TextUnformatted("Edit\303\266r: ImGui (WYSIWYG canvas) + se\303\247ilebilir D3D motoru.");
        ImGui::TextUnformatted("\303\234retim: VS2019 (v142) / MinGW — DX9/DX10/DX11/DX12/OpenGL3.");
        ImGui::TextUnformatted("Temalar: ImGui Dark/Light/Classic + GOD OPS / Midnight Steel / Ammo Tan.");
        ImGui::TextUnformatted("(Ruby/Yellow/Purple Graphite Win32API'ye \303\266zeldi — bilin\303\247li olarak YOK.)");
        ImGui::End();
    }

    // ---- v8.3: DİYALOG Z-SIRASI DÜZELTMESİ ----
    // canvas her karede tasarım formunu görüntü yığınının en önüne taşır (form,
    // canvas zeminini ve panelleri örtmesin diye). Diyalog pencereleri önceki
    // karelerde oluşturulduğu için formun ALTINDA kalırdı → "Derleme Merkezi
    // formun arkasında kalıyor, tıklanamıyor". Kare sonunda AÇIK DİYALOĞU
    // (birden fazlaysa en son gönderilen) yığının en önüne geri taşıyarak
    // diyaloğun daima formun üstünde ve TIKLANABİLİR kalmasını garantile.
    // Kullanıcı forma tıklayıp odayı forma kapsa bile sonraki karede panel
    // yeniden öne gelir (bu çağrı kare SONUNDA çalıştığı için her zaman kazanır).
    // Açık POPUP varken taşıma YAPILMAZ — panelin combo açılır listesi diyalogun
    // üstünde kalmalı (canvas'taki popup guard'ı ile aynı mantık).
    if (AnyDialogOpen()
        && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
        ImGuiWindow* dw = nullptr;
        if      (s_buildOpen)    dw = ImGui::FindWindowByName(kDlgBuild);
        else if (s_genDialog)    dw = ImGui::FindWindowByName(kDlgGen);
        else if (s_newProjOpen)  dw = ImGui::FindWindowByName(kDlgNewProj);
        else if (s_projectsOpen) dw = ImGui::FindWindowByName(kDlgProjects);
        else                     dw = ImGui::FindWindowByName(kDlgAbout);
        if (dw) ImGui::BringWindowToDisplayFront(dw);
    }

    HandleShortcuts(io);
}

} // namespace ui_editor
