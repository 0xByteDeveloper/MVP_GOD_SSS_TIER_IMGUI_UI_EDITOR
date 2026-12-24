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
    std::string folder;        // üst klasör → <folder>/<name>/<name>.vcxproj + <folder>/<name>.sln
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
bool OpenInVS(ProjectEntry& e, std::string* err = nullptr);   // VS başlat + lastOpened güncelle
bool OpenFolder(const ProjectEntry& e);                       // explorer'da klasör
bool LoadDesign(const ProjectEntry& e);                       // Forms.info'yu editöre yükle
bool UpdateProject(ProjectEntry& e, std::string* err = nullptr); // editördeki TASARIMI mevcut projeye yeniden yaz

// şimdi bilgisi ("2026-12-04 14:32")
std::string NowStr();

} // namespace projmgr
