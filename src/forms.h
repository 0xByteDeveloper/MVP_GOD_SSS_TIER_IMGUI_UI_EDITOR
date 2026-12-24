// ============================================================================
//  forms.h — çok formlu proje katmanı (park/unpark + Forms.info klasör formatı)
//  Özgün M2GodWin32 Faz 2.7 yapısının ImGui karşılığı:
//    Tek dosya : Proje.imgod
//    Klasör    : Forms.info + Form1.info + Form2.info ...
// ============================================================================
#pragma once
#include "model.h"
#include <vector>
#include <deque>

namespace forms {

struct FormEntry {
    std::string name;              // "Form1"
    Model model;                   // her formun kendi modeli + undo yığını
    bool parked = true;            // listede duruyor, tasarım yüzeyinde değil
    bool viewClosed = false;       // v7.6: formun X ile tasarım yüzeyinde kapatılması (projeden SİLİNMEZ)
};

void Init();                       // tek boş Form1 ile başlat
size_t Count();
int  ActiveIndex();
FormEntry* Active();
FormEntry* At(size_t i);
std::vector<FormEntry>& All();

// g_model ↔ aktif form senkronizasyonu (park/unpark)
void ParkActiveToModel();      // g_model → aktif form girdisi (kayıt/üretim öncesi çağır)

// form komutları
std::string NewForm(const std::string& baseName = "");   // yeni ad döner
void RenameActive(const std::string& newName);
bool DeleteAt(int index);
void SwitchTo(int index);          // aktif formu değiştir (aktif olana park/unpark)
bool ViewClosed(int index);        // v7.6: form X ile tasarım yüzeyinde kapalı mı?
void SetViewClosed(int index, bool);   // v7.6: X ile kapat / listeden tıklayınca yeniden aç

// v7.4 — açılış formu (derlenince İLK açılacak form) + panel modu
std::string StartupForm();                     // "" = listedeki ilk form
void SetStartupForm(const std::string& name);  // yalnız varolan forma işaretlenebilir
int  StartupIndex();                           // açılış formunun indeksi (varsayılan 0)
bool PanelApp();                               // v7.5: true = "Panel: VAR" (uygulama 'IMOD — Uygulama' konak penceresinde) / false = "Panel: YOK" (form kendi çerçevesiz penceresinde)
void SetPanelApp(bool on);                     // Forms.info'da kalıcı (PanelVar anahtarı)
bool PanelScene();                            // v8.0: true = "Panel: SCENE" (DLL'de: formlar OYUNUN SAHNESİNDE — lpd3d gibi cihaz bulma + EndScene kancası)
void SetPanelScene(bool on);                   // Forms.info'da kalıcı (PanelScene anahtarı)

// v7.7 — "Proje: EXE / DLL" üretim hedefi (araç çubuğu düğmesi)
//   EXE (varsayılan) : normal wWinMain uygulaması
//   DLL              : enjeksiyon modu — DllMain + kendi iş parçacığında HER
//                      FORM kendi çerçevesiz penceresiyle (Panel:YOK gibi);
//                      konağın penceresinden BAĞIMSIZ, dışına sürüklenebilir.
//                      INSERT tuşu menüyü açar/kapar; imod_start/imod_stop dışa açılır.
bool ProjectDll();                             // true = DLL üretimi
void SetProjectDll(bool on);                   // Forms.info'da kalıcı (ProjectDll anahtarı)

// proje kaydet/yükle
bool SaveProjectAs(const std::string& path);       // .imgod tek dosya (ProjectDir'e bağlar)
bool SaveProjectTo(const std::string& path);       // v7.2: saf yazım — ProjectDir/.dirty DOKUNMAZ (oturum kaydı)
bool LoadProject(const std::string& path);        // .imgod VEYA Forms.info algılar
bool SaveFolderProject(const std::string& dir);   // Forms.info + FormN.info
bool LoadFolderProject(const std::string& infoPath);

std::string ProjectDir();          // son kayıt klasörü
void SetProjectDir(const std::string& d);

// kod gezgini yardımcıları
std::vector<Ctrl*> ObjectsOf(int formIndex);
std::vector<std::pair<std::string, std::string>> FormEventsOf(int formIndex);

} // namespace forms
