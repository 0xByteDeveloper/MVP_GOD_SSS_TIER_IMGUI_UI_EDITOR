// ui_editor.h — editör kabuğu (menüler, paneller, başlangıç ekranı, üretim diyaloğu)
#pragma once
#include "imgod.h"
#include "imgui.h"

struct Ctrl;

// editör çapığı durum (editor_main.cpp ile paylaşılır)
struct EditorState {
    int  welcome = 1;              // 1: başlangıç ekranı aktif
    int  editorBackend = 0;       // EditorBackend enum değeri (editörün kendi motoru)
    bool wantQuit = false;
};

namespace ui_editor {

// ana çizim — welcome!=0 iken başlangıç ekranı, değilse editör kabuğu
void Draw(EditorState* es, ImGuiIO& io);

// otomasyon/CLI kancaları
void SetSelftest(const std::string& scriptPath);
void SetPendingOpen(const std::string& projectPath);

// ortak yardımcılar (paneller arası paylaşım)
bool ToolbarButton(const char* label, const char* desc, bool enabled = true);
void StatusUpdate(const std::string& s);

// v7.1 — çift tık akışı (canvas + olay paneli): işleyiciyi garantile, projeye
// senkronla, VS'de <Form>.cpp'nin <nesne>_<Olay> satırına git (M2God davranışı)
void OnWidgetDoubleClick(Ctrl* c);
void OnFormDoubleClick();
void GotoEventHandler(const std::string& objName, const std::string& evName, bool isForm);

// native dosya diyalogları
// v7.2: initialDir — diyalogun açılacağı klasör (boş = Windows kararı)
std::string OpenDlg(const char* title, const char* filter, const std::string& initialDir = std::string());
std::string SaveDlg(const char* title, const char* filter, const char* defExt);

// editör küreselleri
extern bool g_showToolbox, g_showCodetree, g_showForms, g_showProps;

// v8.3 — herhangi bir editör DİYALOG penceresi açık mı?
// (Derleme Merkezi, Kod Üret, Yeni Proje, Projelerim, Hakkında)
// canvas bu bilgiyle "tasarım formunu her karede en öne taşı" davranışını
// askıya alır — yoksa diyaloglar formun arkasında kalıp TIKLANAMAZDI.
bool AnyDialogOpen();

} // namespace ui_editor
