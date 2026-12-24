// ============================================================================
//  projmgr.h — Proje Yöneticisi + "Projelerim" geçmişi (v7)
//  Kullanıcı talebi: "proje ismi girip vs2019 C++ sln oluşturucak,
//  projelerim geçmişi olacak yani UI editörden oluşturulan proje listesini
//  görebilecek geçmişe dönük."
//
//    * CreateProject() — isim + klasör (+isteğe bağlı VS seçimi) → tam VS2019
//      çözümü üretir (SDK referanslı: %APPDATA%\imgui_sdk include/lib)
//    * Geçmiş: %APPDATA%\imgui_sdk\editor\projects.json — açılışta yüklenir,
//      her üretim/açılışta güncellenir (isim, tarih, yol, VS, motor, tema)
//    * OpenInVS() — "formda bir şeye tıklayınca VS2019 açılsın" (Faz 2.30
//      davranışı): vswhere → devenv <sln>; bulunamazsa .sln ilişkilendirmesi
// ============================================================================
#pragma once
#include <string>
#include <vector>

namespace projmgr {

struct ProjectEntry {
    std::string name;          // "DenemImgui"
    std::string dir;           // proje klasörü (vcxproj'un olduğu yer)
    std::string sln;           // <dir üstü>/<name>.sln tam yolu
    std::string created;       // "2026-12-04 14:32"
    std::string lastOpened;    // son VS'de açılma ("-" = hiç)
    int  vsYear = 2019;        // 2017/2019/2022; 0 = seçilmedi (otomatik)
    int  backend = 0;          // EditorBackend (üretimdeki motor)
    int  themeId = 0;          // üretim teması
};

struct CreateParams {
    std::string name;          // proje adı (sanitize edilir)
    std::string folder;        // üst klasör → <folder>/<name>/ içinde HER ŞEY
                               // (v7.2: .sln artık <folder>/<name>/<name>.sln — klasör dışında değil)
    int  vsYear = 2019;        // VS seçimi (0 = seçilmedi → v142/VS2019 üret)
    int  backend = 0;          // EditorBackend::DX11
    int  themeId = 0;
    bool openAfter = true;     // üretimden hemen sonra VS'de aç
};

// --- yardımcılar ---
std::string DefaultLocation();                    // %USERPROFILE%\Documents
std::string SanitizeName(const std::string& in);  // geçersiz karakterleri _ yapar
bool IsValidName(const std::string& in);          // boş/sadece işaret mi

// --- proje oluşturma (tam çözüm üretimi) ---
// err: insan okur hata. Başarıda geçmişe ekler + kaydeder.
bool CreateProject(const CreateParams& p, std::string* err = nullptr);

// --- geçmiş ---
std::vector<ProjectEntry>& History();             // önbellek (ilk çağrıda yükler)
void ReloadHistory();
void SaveHistory();
size_t Count();
void Remove(size_t idx);                          // geçmişten sil (diskten SİLMEZ)
void RemoveMissing();                             // diskte kalmamışları temizle

// --- eylemler ---
bool OpenInVS(ProjectEntry& e, std::string* err = nullptr, std::string* note = nullptr);   // VS başlat + lastOpened güncelle (note: "zaten açık" bilgisi)
bool OpenFolder(const ProjectEntry& e);                       // explorer'da klasör
// v7.2: tasarımı yükle. Forms.info VARSA geri yüklenir; YOKSA boş Form1 ile
// açılır ve proje AKTİF yapılır (senkron bir sonraki değişiklikte Forms.info'yu
// yazar — eski/v7.0 projeleri böyle kurtarılır). note: insan-okur sonuç;
// hadDesign: Forms.info diskte var mıydı.
bool LoadDesign(const ProjectEntry& e, std::string* note = nullptr, bool* hadDesign = nullptr);
bool UpdateProject(ProjectEntry& e, std::string* err = nullptr); // editördeki TASARIMI mevcut projeye yeniden yaz

// v7.2: TAM açılış — tasarımı yükle + VS'de aç + geçmişı tazele.
// ("çift tıkladığımda VS açılıyor ama editör tasarımı yüklemiyor" köküne çözüm)
bool OpenProjectFull(ProjectEntry& e, std::string* status = nullptr);

// v7.2: geçmişte olmayan bir projeyi (ör. VS'ye bağlanırken bulunan) kaydet + aktif yap
ProjectEntry* AdoptProject(const std::string& dir, const std::string& sln, int vsYear = 0);

// ---------------------------------------------------------------------------
//  v7.1 — AKTİF PROJE + OTOMATİK SENKRON ("editörde değiştir → derle → gör")
//  Kullanıcı talebi: "button ekledim, VS projesine eklenmedi" — artık aktif
//  proje tasarım değiştikçe (~1 sn sonra) kendiliğinden yeniden yazılır.
// ---------------------------------------------------------------------------
void SetActive(int idx);                    // -1 = aktif proje yok
void SetActiveByDir(const std::string& dir);
ProjectEntry* ActiveProject();              // null = aktif yok
std::string ActiveDir();                    // boş = aktif yok

// aktif projeye TAM senkron: Forms.info + tüm kod (gövdeler korunarak).
// status: insan-okur özet ("2 form, 6 nesne — 14:32:05")
bool SyncActiveProject(std::string* status = nullptr, std::string* err = nullptr);

// otomatik senkron motoru — HER KAREDE çağrılır (Draw başı).
// designDirty: g_modelDirty. Değişimden AUTOSYNC_DELAY sn sonra bir kez yazar.
void AutoSyncTick(double now, bool designDirty);

// durum çubuğu metni: "Senkron: DenemImgui ✓ 14:32" (aktif yoksa boş)
std::string SyncStatusText();
// otomatik senkron açık mı (ayar; kapalıysa elle F7/Çift tık yine çalışır)
extern bool g_autoSync;
extern double AUTOSYNC_DELAY;

// şimdi bilgisi ("2026-12-04 14:32")
std::string NowStr();

// ---------------------------------------------------------------------------
//  v7.2 — OTURUM OTOMATİK KAYDI ("editör formu kaydetmiyor" şikayeti)
//  Projeye bağlı olmayan tasarımlar (VS'siz mod / aktif proje yokken) düzen
//  değiştikçe %APPDATA%\imgui_sdk\editor\session.imgod'a kendiliğinden yazılır.
//  Çıkışta da bir kez yazılır. Welcome ekranından geri yüklenebilir.
// ---------------------------------------------------------------------------
std::string SessionPath();               // %APPDATA%\imgui_sdk\editor\session.imgod
bool SessionExists();                    // kayıtlı oturum var mı
bool SessionSave();                      // şimdi yaz (aktif proje yoksa anlamlı)
bool SessionLoad();                      // editöre geri yükle
void SessionAutosaveTick(double now, bool designDirty);   // Draw içinde çağrılır

} // namespace projmgr
