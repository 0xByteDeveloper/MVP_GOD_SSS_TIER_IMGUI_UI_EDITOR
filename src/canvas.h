// ============================================================================
//  canvas.h — tasarım yüzeyi: WYSIWYG ImGui formu + çoklu seçim + taşıma +
//  boyutlandırma + rubber band + imleç geri bildirimi.
//  Canvas, üretilen kodla BİREBİR aynı ImGui çağrı dizisini kullanır:
//    * form ÜRETİM temasıyla çizilir (theme::PushProduction)
//    * nesne başına stil/renk Push'ları objstyle ile (kod üretimiyle aynı)
//    * tüm widget kimlikleri "metin##ad" — ImGui ID çakışması imkansız
// ============================================================================
#pragma once
#include "imgod.h"
#include "model.h"
#include "imgui.h"
#include "snap.h"      // v8.10: GetSnapGuides kancası (kılavuz çizgi takimleri)

namespace canvas {

// merkez paneli çiz (sınırlayıcı dikdörtgen canvas alanı)
void Draw(const ImVec2& rectMin, const ImVec2& rectMax);

// araç kutusundan arm edilmiş yerleştirme modu (ESC ile iptal)
extern std::string g_armTool;      // boş değilse form tıklaması o nesneyi yerleştirir
extern Ctrl* g_armParent;          // yerleştirme konteyneri (null = form seviyesi)

// arm yardımcıları (araç kutusu tık / çift tık)
void ArmTool(const std::string& tool);
bool IsArmed();
void CancelArm();
// çift tık: nesneyi aktif forma anında ekle (kademeli konum)
bool AddArmedToForm();

// seçim (çoklu seçim modelde — buradan senkronlanır)
void Select(Ctrl* c, bool additive = false);
void SelectForm();
void ClickSelectUnder(ImVec2 pt, bool additive);   // pt: ekran koordinatı — üstteki nesneyi seçer

// v7.9 — tüm sürükleme/boyutlandırma/rubber-band state'ini ANINDA iptal et.
// WM_KILLFOCUS (alt-tab) anında editor_main.cpp'ten çağrılır: bırakma olayı
// (WM_LBUTTONUP) kaçarsa silahlı kalan s_dragBody, dönüşteki ilk tıkla seçili
// nesneyi tıklanan yere IŞINLAMASIN.
void CancelDrag();

// seçili nesnenin form-göreli konumu (ebeveyn zinciri toplanır)
ImVec2 CtrlAbsPos(const Ctrl* c);

// selftest/otomasyon kancaları: gerçek çizim dikdörtgenleri (ekran koordinatı)
void GetFormRect(float* x, float* y, float* w, float* h);          // tasarım formunun gerçek dikdörtgeni
bool ObjRectOf(const std::string& name, float* x, float* y, float* w, float* h);   // nesnenin gerçek dikdörtgeni

// v8.3 — tasarım formunun ImGui PENCERE adı (başlık = Text prop'u).
// z-sırası testlerinde (Derleme Merkezi formun üstünde mi?) ImGui::FindWindowByName
// ile aranan isim — canvas içi başlık hesabıyla birebir aynı kalır.
const char* FormWindowTitle();

// v8.10 — o anki hizalama kılavuzları (sürükleme sırasında dolu; selftest
// "snaplines" komutu için). Eksen başına 3'e kadar: e[0]=sol/üst kenar,
// e[1]=merkez, e[2]=sağ/alt kenar.
void GetSnapGuides(snap::GuideSet* gx, snap::GuideSet* gy);

} // namespace canvas
