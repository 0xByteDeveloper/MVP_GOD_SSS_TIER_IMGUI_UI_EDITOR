// ============================================================================
// Global.h — IMOD SDK v2 (IMGUI GOD SSS TIER — API adı: IMOD, v7.4)
// WinForms benzeri sözdizimiyle ImGui nesneleri: button1->Text, slider1->Value
// Tema paletleri (GOD OPS / Midnight Steel / Ammo Tan), Timer, çok formlu runtime.
// v7.4: IGOD → IMOD yeniden adlandırıldı (eski IGOD:: adı alias olarak yaşar),
//       CloseForm (tam kapatma — state sıfırlanır), Panel:YOK (kendi çerçevesiz
//       penceresi) modu.
// ImGui >= 1.90 ile derlenir (ürün 1.91.8 ile test edildi).
// ============================================================================
#pragma once
#include "imgui.h"
#include <windows.h>
#include <cstring>
#include <string>
#include <vector>
#include <functional>
#include <cmath>

namespace IMOD {

// —— ortak yardımcı ———————————————————————————————————————————————————
// etiketi avail genişliğine sığdır (taşarsa "..." ile kısalt, UTF-8 güvenli).
// Editör canvas'ı AYNI algoritmayı kullanır (WYSIWYG).
inline std::string FitTextToWidth(const std::string& text, float avail) {
    if (avail <= 8.0f) return text;
    if (ImGui::CalcTextSize(text.c_str(), NULL, true).x <= avail) return text;
    const std::string ell = "...";
    float budget = avail - ImGui::CalcTextSize(ell.c_str()).x;
    size_t i = 0;
    while (i < text.size()) {
        size_t len = 1;
        unsigned char ch = (unsigned char)text[i];
        if (ch >= 0xF0) len = 4; else if (ch >= 0xE0) len = 3; else if (ch >= 0xC0) len = 2;
        if (i + len > text.size()) len = text.size() - i;
        if (ImGui::CalcTextSize(text.c_str(), text.c_str() + i + len, true).x > budget) break;
        i += len;
    }
    std::string out = text.substr(0, i);
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out + ell;
}

// —— 6. TUR ortak yardımcı —————————————————————————————————————————————
// Tek-satır çerçeve ailesi yüksekliği: FramePadding.y = (h - FontSize) * 0.5
// → çerçeve satırı h olur. Editör canvas'ı AYNI dönüşümü uygular (WYSIWYG):
// TextBox/InputInt/InputFloat/Combo/Slider*/Drag* + Checkbox/RadioButton.
// h <= 0 ya da fontSize'den küçükse push YOK (ImGui varsayılan yükseklik).
inline bool PushFrameHeight(float h) {
    if (h <= 0) return false;
    float padY = (h - ImGui::GetFontSize()) * 0.5f;
    if (padY < 0.0f) return false;
    ImVec2 fp = ImGui::GetStyle().FramePadding;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(fp.x, padY));
    return true;
}

// —— nesne sarmalayıcıları ---------------------------------------------------
struct Button {
    std::string Text;  ImVec2 SizeArg = ImVec2(0, 0);
    bool Hovered = false, Held = false, Clicked = false;
    Button() {}
    Button(const std::string& t, ImVec2 sz) : Text(t), SizeArg(sz) {}
    bool Draw() {
        Clicked = ImGui::Button(Text.c_str(), SizeArg);
        Hovered = ImGui::IsItemHovered();
        Held = ImGui::IsItemActive();
        return Clicked;
    }
    bool Draw(const ImVec2& at) {
        ImGui::SetCursorPos(at);
        return Draw();
    }
};
struct Checkbox {
    std::string Text;  bool Checked = false;
    bool Checked0 = false;         // tasarım başlangıcı (her karede senkron — editör WYSIWYG)
    float Width = 0, Height = 0;   // tasarım boyutu (WYSIWYG — canvas aynı dönüşümü uygular)
    Checkbox() {}
    Checkbox(const std::string& t, bool v) : Text(t), Checked(v), Checked0(v) {}
    bool Draw() {
        if (Checked0) { Checked = true; Checked0 = false; }
        bool prev = Checked;
        // BOYUT (WYSIWYG): yükseklik → FramePadding ölçekleme (kare + satır büyür);
        // genişlik → etiket sığdırma. Editör canvas'ı birebir aynı yapar.
        bool padPush = PushFrameHeight(Height);
        float square = ImGui::GetFrameHeight();
        std::string shown = Text;
        if (Width > 0)
            shown = FitTextToWidth(Text, Width - square - ImGui::GetStyle().FramePadding.x * 2.0f);
        ImGui::Checkbox(shown.c_str(), &Checked);
        if (padPush) ImGui::PopStyleVar();
        return Checked != prev;
    }
};
struct RadioButton {
    std::string Text;  bool Active = false;
    float Width = 0, Height = 0;   // tasarım boyutu (WYSIWYG)
    bool Draw() {
        bool padPush = PushFrameHeight(Height);
        float square = ImGui::GetFrameHeight();
        std::string shown = Text;
        if (Width > 0)
            shown = FitTextToWidth(Text, Width - square - ImGui::GetStyle().FramePadding.x * 2.0f);
        bool clicked = ImGui::RadioButton(shown.c_str(), Active);
        if (padPush) ImGui::PopStyleVar();
        return clicked;
    }
};
struct SliderFloat {
    std::string Text = "Değer";  float Value = 0, Min = 0, Max = 100;
    std::string Format = "%.1f";  float Width = 0, Height = 0;   // >0: tasarımdan boyut (WYSIWYG)
    SliderFloat() {}
    SliderFloat(const std::string& t, float v, float mn, float mx) : Text(t), Value(v), Min(mn), Max(mx) {}
    bool Draw() {
        // 6. TUR: yükseklik FramePadding ölçeklemesi — editör canvas'ı aynı
        // dönüşümü uygular (WYSIWYG). IMOD::PushFrameHeight yardımcısı ortak.
        bool padPush = PushFrameHeight(Height);
        if (Width > 0) ImGui::SetNextItemWidth(Width);
        bool ch = ImGui::SliderFloat(Text.c_str(), &Value, Min, Max, Format.c_str());
        if (padPush) ImGui::PopStyleVar();
        return ch;
    }
};
struct SliderInt {
    std::string Text = "Değer";  int Value = 0, Min = 0, Max = 100;
    std::string Format = "%d";  float Width = 0, Height = 0;   // >0: tasarımdan boyut
    bool Draw() {
        bool padPush = PushFrameHeight(Height);
        if (Width > 0) ImGui::SetNextItemWidth(Width);
        bool ch = ImGui::SliderInt(Text.c_str(), &Value, Min, Max, Format.c_str());
        if (padPush) ImGui::PopStyleVar();
        return ch;
    }
};
struct DragFloat {
    std::string Text = "Değer";  float Value = 0, Min = 0, Max = 100, Speed = 1;
    float Width = 0, Height = 0;   // >0: tasarımdan boyut (WYSIWYG)
    bool Draw() {
        bool padPush = PushFrameHeight(Height);
        if (Width > 0) ImGui::SetNextItemWidth(Width);
        bool ch = ImGui::DragFloat(Text.c_str(), &Value, Speed, Min, Max);
        if (padPush) ImGui::PopStyleVar();
        return ch;
    }
};
struct DragInt {
    std::string Text = "Değer";  int Value = 0, Min = 0, Max = 100; float Speed = 1;
    float Width = 0, Height = 0;   // >0: tasarımdan boyut
    bool Draw() {
        bool padPush = PushFrameHeight(Height);
        if (Width > 0) ImGui::SetNextItemWidth(Width);
        bool ch = ImGui::DragInt(Text.c_str(), &Value, Speed, Min, Max);
        if (padPush) ImGui::PopStyleVar();
        return ch;
    }
};
struct InputText {
    std::string Text = "Yazı";   std::string Value;  std::string Hint;
    bool Password = false;  bool ReadOnly = false;
    float Width = 0;   // >0: tasarımdan genişlik (WYSIWYG)
    float Height = 0;  // 6. TUR: >0: tasarımdan yükseklik — FramePadding ölçekleme
    char Buf[512] = {};  bool InitBuf = false;  bool EnterPressed = false;
    InputText() {}
    bool Draw() {
        if (!InitBuf) { snprintf(Buf, sizeof Buf, "%s", Value.c_str()); InitBuf = true; }
        ImGuiInputTextFlags fl = 0;
        if (Password) fl |= ImGuiInputTextFlags_Password;
        if (ReadOnly) fl |= ImGuiInputTextFlags_ReadOnly;
        bool padPush = PushFrameHeight(Height);
        if (Width > 0) ImGui::SetNextItemWidth(Width);
        bool ch = ImGui::InputText(Text.c_str(), Buf, sizeof Buf, fl);
        if (padPush) ImGui::PopStyleVar();
        if (!Hint.empty() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Hint.c_str());
        EnterPressed = ImGui::IsItemEdited() && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsItemDeactivated());
        if (ch) Value = Buf;
        return ch;
    }
};
struct InputTextMultiline {
    std::string Text = "Not";   std::string Value;  bool ReadOnly = false;  ImVec2 Size = ImVec2(280, 120);
    char Buf[4096] = {};  bool InitBuf = false;
    bool Draw() {
        if (!InitBuf) { snprintf(Buf, sizeof Buf, "%s", Value.c_str()); InitBuf = true; }
        ImGuiInputTextFlags _fl = ReadOnly ? ImGuiInputTextFlags_ReadOnly : 0;
        bool ch = ImGui::InputTextMultiline(Text.c_str(), Buf, sizeof Buf, Size, _fl);
        if (ch) Value = Buf;
        return ch;
    }
};
struct InputInt {
    std::string Text = "Sayı";  int Value = 0, Step = 1;
    float Width = 0, Height = 0;   // >0: tasarımdan boyut (WYSIWYG)
    bool Draw() {
        bool padPush = PushFrameHeight(Height);
        if (Width > 0) ImGui::SetNextItemWidth(Width);
        bool ch = ImGui::InputInt(Text.c_str(), &Value, Step);
        if (padPush) ImGui::PopStyleVar();
        return ch;
    }
};
struct InputFloat {
    std::string Text = "Sayı";  float Value = 0; float Step = 1;
    float Width = 0, Height = 0;   // >0: tasarımdan boyut (WYSIWYG)
    bool Draw() {
        bool padPush = PushFrameHeight(Height);
        if (Width > 0) ImGui::SetNextItemWidth(Width);
        bool ch = ImGui::InputFloat(Text.c_str(), &Value, Step);
        if (padPush) ImGui::PopStyleVar();
        return ch;
    }
};
struct Combo {
    std::string Text = "Seçim";  std::vector<std::string> Items;  int Selected = 0;
    float Width = 0, Height = 0;   // >0: tasarımdan boyut (WYSIWYG — SetNextItemWidth + FramePadding)
    Combo() {}
    Combo(const std::vector<std::string>& it) : Items(it) {}
    bool Draw() {
        const char* cur = (Selected >= 0 && Selected < (int)Items.size()) ? Items[Selected].c_str() : "";
        bool padPush = PushFrameHeight(Height);
        if (Width > 0) ImGui::SetNextItemWidth(Width);
        bool ch = false;
        if (ImGui::BeginCombo(Text.c_str(), cur)) {
            for (int i = 0; i < (int)Items.size(); i++) {
                bool sel = (i == Selected);
                if (ImGui::Selectable(Items[i].c_str(), sel) && !sel) { Selected = i; ImGui::EndCombo(); if (padPush) ImGui::PopStyleVar(); return true; }
                if (sel) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        if (padPush) ImGui::PopStyleVar();
        return ch;
    }
};
struct ListBox {
    std::string Text = "Liste";  std::vector<std::string> Items;  int Selected = 0;  int HeightItems = 5;
    ImVec2 Size = ImVec2(0, 0);   // tasarım boyutu — y<=0: HeightItems'ten otomatik (WYSIWYG)
    bool Draw() {
        ImVec2 sz = Size;
        if (sz.y <= 0.0f)
            sz.y = ImGui::GetTextLineHeightWithSpacing() * (HeightItems + 0.25f) + ImGui::GetStyle().FramePadding.y * 2.0f;
        if (ImGui::BeginListBox(Text.c_str(), sz)) {
            for (int i = 0; i < (int)Items.size(); i++) {
                if (ImGui::Selectable(Items[i].c_str(), i == Selected)) Selected = i;
            }
            ImGui::EndListBox();
        }
        return false;
    }
};
struct ColorEdit4 {
    std::string Text = "Renk";  ImVec4 Col = ImVec4(1, 1, 1, 1);
    float Width = 0;   // >0: tasarımdan genişlik (WYSIWYG — girişli kip)
    bool NoInputs = true;   // true: yalnız renk karesi (canvas ile aynı kip)
    bool Draw() {
        if (Width > 0 && !NoInputs) ImGui::SetNextItemWidth(Width);
        return ImGui::ColorEdit4(Text.c_str(), &Col.x, NoInputs ? ImGuiColorEditFlags_NoInputs : 0);
    }
};
struct ProgressBar {
    float Value = 0.5f;  std::string Overlay;  ImVec2 Size = ImVec2(200, 18);
    void Draw() {
        char buf[256]; buf[0] = 0;
        if (!Overlay.empty()) snprintf(buf, sizeof buf, "%s", Overlay.c_str());
        ImGui::ProgressBar(Value, Size, buf[0] ? buf : nullptr);
    }
};
// BOYUTLU AYRAÇ — W×H dolgu çubuğu (ImGuiCol_Separator rengiyle). Editör canvas'ı
// AYNI çubuğu çizer (WYSIWYG). "Kullanıcı: seperator ince çubuk gibi, büyütüp
// küçültemiyorum" — artık gerçek boyutlandırılabilir ayraç.
struct Separator {
    ImVec2 Size = ImVec2(200, 2);
    void Draw() {
        ImGui::Dummy(Size);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                          ImGui::GetColorU32(ImGuiCol_Separator));
    }
};
// BOYUTLU METİN AYRAÇ — metin + w'ye kadar çizgi. ImGui::SeparatorText mevcut
// pencere genişliğine yayıldığından w'lik sıfır-dolgu child'ına alınır.
struct SeparatorText {
    std::string Text = "Bölüm";  float Width = 0;   // 0 = mevcut genişlik
    bool Wrapped = false;
    void Draw() {
        if (Width <= 0) { ImGui::SeparatorText(Text.c_str()); return; }
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::BeginChild((Text + "_stw").c_str(), ImVec2(Width, 0.0f), ImGuiChildFlags_AutoResizeY);
        ImGui::SeparatorText(Text.c_str());
        ImGui::EndChild();
        ImGui::PopStyleVar();
    }
};
// BOYUTLU MADDE METNİ — BulletText kaydırmayı yok sayar: genişlik etiketi
// w'ye sığacak şekilde kısaltır (editör canvas'ı aynı FitTextToWidth'ı kullanır).
struct BulletText {
    std::string Text = "Madde";  float Width = 0;   // 0 = içerik genişliği
    void Draw() {
        std::string shown = Text;
        if (Width > 0)
            shown = FitTextToWidth(Text, Width - (ImGui::GetFontSize() + ImGui::GetStyle().FramePadding.x * 2.0f));
        ImGui::BulletText("%s", shown.c_str());
    }
};
struct PlotLines {
    std::string Text = "Grafik";  std::vector<float> Data;  float ScaleMin = 0, ScaleMax = 1; ImVec2 Size = ImVec2(280, 120);
    void Draw() {
        ImGui::PlotLines(Text.c_str(), Data.data(), (int)Data.size(), 0, nullptr, ScaleMin, ScaleMax, Size);
    }
};
struct PlotHistogram {
    std::string Text = "Histogram";  std::vector<float> Data;  ImVec2 Size = ImVec2(280, 120);
    void Draw() { ImGui::PlotHistogram(Text.c_str(), Data.data(), (int)Data.size(), 0, nullptr, FLT_MAX, FLT_MAX, Size); }
};
// konteynerler
struct ChildWindow {
    std::string Text = "Child";  ImVec2 Size = ImVec2(300, 200);  bool Border = true;
    bool Begin() {
        ImGuiChildFlags cf = Border ? ImGuiChildFlags_Borders : 0;
        return ImGui::BeginChild(Text.c_str(), Size, cf);
    }
    void End() { ImGui::EndChild(); }
};
struct GroupBox {
    std::string Text = "Grup";  std::string Id;  ImVec2 Size = ImVec2(320, 160);
    // 6. TUR DÜZELTİLDİ: çerçeve/başlık dikdörtgeni BEGIN'de (child penceresinden)
    // alınır. Eski kod çocuklar çizildikten SONRA GetItemRectMin alıyordu → SON
    // ÇOCUĞUN dikdörtgeni geliyordu → çerçeve/başlık yanlış yerde (başlık
    // son çocuğun ÜZERİNE çizilirdy). Editör canvas'ı aynı düzeltmeyi içerir.
    ImVec2 RectMin = ImVec2(0, 0), RectMax = ImVec2(0, 0);
    bool Begin() {
        // WinForms GroupBox görünümü: çerçeveli child + üst kenarda başlık
        // Id boşsa Text+"_grp" — editör üretimi benzersiz Id bağlar
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 4.0f);
        ImGui::BeginChild(Id.empty() ? (Text + "_grp").c_str() : (Id + "_grp").c_str(), Size, ImGuiChildFlags_Borders);
        RectMin = ImGui::GetWindowPos();
        ImVec2 wsz = ImGui::GetWindowSize();
        RectMax = ImVec2(RectMin.x + wsz.x, RectMin.y + wsz.y);
        return true;
    }
    void End() {
        // çocuklar kapandı: çerçeve + başlık çiz (Begin'de alınan child dikdörtgesi)
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 rmin = RectMin, rmax = RectMax;
        dl->AddRect(rmin, rmax, ImGui::GetColorU32(ImGuiCol_Border), 4.0f);
        ImVec2 ts = ImGui::CalcTextSize(Text.c_str());
        ImVec2 lp = ImVec2(rmin.x + 8, rmin.y - ts.y * 0.5f);
        dl->AddRectFilled(ImVec2(lp.x - 4, lp.y - 1), ImVec2(lp.x + ts.x + 4, lp.y + ts.y + 1), ImGui::GetColorU32(ImGuiCol_WindowBg));
        dl->AddText(lp, ImGui::GetColorU32(ImGuiCol_Text), Text.c_str());
    }
};
struct Panel {
    // WinForms Panel karşılığı: kenarlıklı child bölge (bağımsız kaydırılabilir
    // yüzey). Text yalnızca benzersiz child kimliği için ("Görünür##panel1").
    std::string Text = "Panel";  ImVec2 Size = ImVec2(300, 200);
    bool Border = true;  float Rounding = -1.0f;
    bool Begin() {
        if (Rounding >= 0.0f) ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, Rounding);
        ImGuiChildFlags cf = Border ? ImGuiChildFlags_Borders : 0;
        return ImGui::BeginChild(Text.c_str(), Size, cf);
    }
    void End() {
        ImGui::EndChild();
        if (Rounding >= 0.0f) ImGui::PopStyleVar();
    }
};
struct CollapsingHeader {
    std::string Text = "Başlık";  bool DefaultOpen = true;
    float Width = 0;   // >0: başlık bu genişlikte sınırlanır (child-clip — WYSIWYG)
    bool Wrapped = false, WasOpen = false;
    bool Begin() {
        if (Width > 0) {
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
            ImGui::BeginChild((Text + "_hcw").c_str(), ImVec2(Width, 0.0f), ImGuiChildFlags_AutoResizeY);
            Wrapped = true;
        }
        ImGuiTreeNodeFlags fl = DefaultOpen ? ImGuiTreeNodeFlags_DefaultOpen : 0;
        WasOpen = ImGui::CollapsingHeader(Text.c_str(), fl);
        return WasOpen;
    }
    // HER ZAMAN çağrılır (üretim: if (Begin()){çocuklar} End();) — child dengesi
    void End() { if (Wrapped) { ImGui::EndChild(); ImGui::PopStyleVar(); Wrapped = false; } }
};
struct TreeNode {
    std::string Text = "Düğüm";  bool DefaultOpen = false;
    float Width = 0;   // >0: düğüm bu genişlikte sınırlanır (child-clip — WYSIWYG)
    bool Wrapped = false, WasOpen = false;
    bool Begin() {
        if (Width > 0) {
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
            ImGui::BeginChild((Text + "_ncw").c_str(), ImVec2(Width, 0.0f), ImGuiChildFlags_AutoResizeY);
            Wrapped = true;
        }
        ImGuiTreeNodeFlags fl = DefaultOpen ? ImGuiTreeNodeFlags_DefaultOpen : 0;
        WasOpen = ImGui::TreeNodeEx(Text.c_str(), fl);
        return WasOpen;
    }
    // HER ZAMAN çağrılır — TreePop yalnız açıksa (dengeli)
    void End() {
        if (WasOpen) ImGui::TreePop();
        if (Wrapped) { ImGui::EndChild(); ImGui::PopStyleVar(); Wrapped = false; }
    }
};
struct TabBar {
    // BOYUT (WYSIWYG): sekmeler W×H sıfır-dolgu child bölgesine çizilir —
    // genişlik VE yükseklik tasarım boyutu. Editör canvas'ı aynı sarmalama.
    std::string Text = "Sekmeler";  ImVec2 Size = ImVec2(0, 0);
    bool BarOk = false;
    bool Begin() {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::BeginChild((Text + "_tbw").c_str(), Size, ImGuiChildFlags_None);
        BarOk = ImGui::BeginTabBar((Text + "_tb").c_str(), ImGuiTabBarFlags_None);
        return BarOk;
    }
    void End() {
        if (BarOk) ImGui::EndTabBar();
        ImGui::EndChild();
        ImGui::PopStyleVar();
    }
};
struct ModalPopup {
    std::string Text = "Pencere";  bool OpenReq = false;
    void Open() { OpenReq = true; }
    void Close() { OpenReq = false; ImGui::CloseCurrentPopup(); }
    bool Begin() {
        if (OpenReq && !ImGui::IsPopupOpen(Text.c_str()))
            ImGui::OpenPopup(Text.c_str());
        OpenReq = false;
        return ImGui::BeginPopupModal(Text.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize);
    }
    void End() { ImGui::EndPopup(); }
    void Draw() {
        if (Begin()) {
            End();
        }
    }
};
struct Table {
    std::string Text = "Tablo";  int Columns = 3, Rows = 3;
    std::vector<std::string> Headers;
    float Width = 0;   // >0: tasarımdan genişlik (WYSIWYG — outer_size.x)
    void Draw() {
        ImVec2 outer(Width > 0 ? Width : 0.0f, 0.0f);
        if (ImGui::BeginTable((Text + "_tbl").c_str(), Columns, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg, outer)) {
            for (auto& h : Headers) ImGui::TableSetupColumn(h.c_str());
            ImGui::TableHeadersRow();
            for (int r = 0; r < Rows; r++) {
                ImGui::TableNextRow();
                for (int cidx = 0; cidx < Columns; cidx++) {
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted("-");
                }
            }
            ImGui::EndTable();
        }
    }
};
struct MenuBarWrap {
    std::vector<std::string> Menus;                  // "Dosya", "Düzen"...
    std::vector<std::string> Commands;               // "Dosya: Çıkış" biçiminde
    std::string LastCommand;                          // son tıklanan komut (MenuClick'te)
    bool Draw() {
        bool clicked = false;
        if (ImGui::BeginMenuBar()) {
            for (auto& m : Menus) {
                if (ImGui::BeginMenu(m.c_str())) {
                    for (auto& cmd : Commands) {
                        size_t c = cmd.find(':');
                        if (c == std::string::npos) continue;
                        std::string owner = cmd.substr(0, c);
                        std::string item = TrimA2(cmd.substr(c + 1));
                        if (owner != m) continue;
                        if (ImGui::MenuItem(item.c_str())) { LastCommand = m + ":" + item; clicked = true; }
                    }
                    ImGui::EndMenu();
                }
            }
            ImGui::EndMenuBar();
        }
        return clicked;
    }
    static std::string TrimA2(const std::string& s) {
        size_t a = 0, b = s.size();
        while (a < b && (s[a] == ' ')) a++;
        while (b > a && (s[b-1] == ' ')) b--;
        return s.substr(a, b - a);
    }
};
struct FontRef {
    std::string Name = "Arial";  float Size = 18;  bool Bold = false;
    ImFont* Resolve() {
        ImGuiIO& io = ImGui::GetIO();
        ImFontAtlas* atlas = io.Fonts;
        ImFont* f = atlas ? atlas->AddFontFromFileTTF(Name.c_str(), Size) : nullptr;
        return f;
    }
};
// —— bileşenler ---------------------------------------------------------------
struct Timer {
    int Interval = 1000;     // ms
    bool Enabled = false;
    std::function<void()> Tick;
    double accum = 0.0;
    void FrameTick(float dtSec) {
        if (!Enabled || Interval <= 0) return;
        accum += dtSec * 1000.0;
        while (accum >= (double)Interval) {
            accum -= (double)Interval;
            if (Tick) Tick();
        }
    }
};
// —— form temeli + uygulama kütüğü --------------------------------------------
// v7.3: Name alanı + ada göre form arama/açma — formlar arası geçiş:
//   IMOD::g_app->GotoForm("Form2");  → diğerlerini kapatır, Form2'yi açar (geçiş)
//   IMOD::g_app->ShowForm("Form2");  → Form2'yi açar (diğerleri açık kalır)
//   IMOD::g_app->HideForm("Form1");  → yalnız Form1'i gizler (state HATIRLANIR)
// v7.4:
//   IMOD::g_app->CloseForm("Form2"); → Form2'yi TAMAMEN kapatır — bir daha
//                                     açıldığında tasarım durumundan başlar
//                                     (TextBox'a yazdığın yazı SİLİNİR)
//   IMOD::g_app->Find("Form2");      → FormBase* (İŞARETÇİ döner, integer değil!)
// v7.6 "Panel: YOK" → HER FORM kendi penceresinde: ShowForm yeni pencere açar,
//   başlıktaki küçük X düğmesi CloseForm ile aynı işi yapar (TAM kapatma).
//                                     kendi tipine çevirip kontrollere erişirsin:
//                                       Form2* f2 = (Form2*)IMOD::g_app->Find("Form2");
//                                       if (f2) f2->textBox1.Value = u8"selam";
struct FormBase {
    const char* Name = "";     // form adı ("Form1") — ShowForm/GotoForm aramasında
    int DesignW = 430, DesignH = 460;   // tasarım boyutu (Panel:YOK — pencere boyutu)
    const char* Title = "";    // tasarım başlığı (Panel:YOK — pencere/görev çubuğu başlığı)
    bool Loaded = false;
    bool Visible = false;
    std::vector<Timer*> Timers;
    virtual ~FormBase() {}
    virtual void Render() = 0;
    virtual void OnLoad() {}
    virtual void Reset() {}                 // v7.4: tasarım durumuna döner (CloseForm çağırır)
    void TickTimers(float dtSec) {
        for (auto* t : Timers) t->FrameTick(dtSec);
    }
    void Show() { Visible = true; Loaded = false; }
    void Hide() { Visible = false; }        // gizle — state yerinde kalır
    void Close() {                          // v7.4: TAM kapatma — state sıfırlanır
        Visible = false;
        Loaded = false;
        Reset();
    }
};
struct App {
    std::vector<FormBase*> Forms;
    // v7.6 "Panel: YOK" — main.cpp bağlar: HER FORM kendi çerçevesiz penceresinde
    // çizilir. Bu geri çağrı formun TÜM karesini yönetir (pencere açma, OnLoad,
    // Timer, Render, çizim + sunum) — doğru ImGui bağlamı aktifken çalışır.
    // nullptr = "Panel: VAR" (klasik konak pencere: formlar paylaşılan çerçevede
    // yüzen ImGui pencereleridir). ShowForm("Form2") → YOK modunda YENİ pencere.
    void (*HostFrame)(FormBase* f, float dtSec) = nullptr;
    bool Floating = false;   // v8.0: true = SAHNE modu — form OYUN SAHNESİNDE serbest yüzen
                             // ImGui penceresi olarak çizilir (dllmain.cpp F9 ile değiştirir)
    void Register(FormBase* f) { Forms.push_back(f); }
    void Frame(float dtSec) {
        for (auto* f : Forms) {
            if (!f->Visible) continue;
            if (HostFrame) { HostFrame(f, dtSec); continue; }   // v7.6: kendi penceresi
            if (!f->Loaded) { f->OnLoad(); f->Loaded = true; }
            f->TickTimers(dtSec);
            f->Render();
        }
    }
    bool AnyVisible() { for (auto* f : Forms) if (f->Visible) return true; return false; }
    // v7.3 — ada göre form erişimi (main.cpp her formu Name ile kaydeder)
    FormBase* Find(const char* name) {
        if (!name) return nullptr;
        for (auto* f : Forms) if (f->Name && strcmp(f->Name, name) == 0) return f;
        return nullptr;
    }
    void ShowForm(const char* name) { FormBase* f = Find(name); if (f) f->Show(); }   // v7.6: YOK modunda YENİ pencere açar
    void HideForm(const char* name) { FormBase* f = Find(name); if (f) f->Hide(); }
    // v7.4 — TAM kapatma: gizler + tasarım durumuna sıfırlar (TextBox yazısı,
    // CheckBox durumu... silinir; bir daha Show/ShowForm/GotoForm ile açılınca
    // form İLK GÜNKÜ haliyle gelir ve OnLoad yeniden çalışır)
    void CloseForm(const char* name) { FormBase* f = Find(name); if (f) f->Close(); }
    // FORMLAR ARASI GEÇİŞ: diğer tüm formları kapatır, verilen formu açar
    // (WinForms'taki this->Hide(); form2->Show(); ikilisinin tek satırlısı)
    void GotoForm(const char* name) {
        FormBase* f = Find(name); if (!f) return;
        for (auto* o : Forms) if (o != f) o->Hide();
        f->Show();
    }
};
extern App* g_app;

// —— fontlar: fonts/DejaVuSans.ttf (exe yanı/üstleri) — Türkçe destek ------
// v7.7: DLL üretiminde dllmain.cpp bu makroyu KENDİ modülüne bağlar — fontlar
// DLL'İN yanında aranır (enjekte edilen işlemin klasörü DEĞİL). EXE üretiminde
// makro tanımsız kalır → nullptr = exe'nin kendisi (önceki davranış).
#ifndef IMOD_MODULE
#define IMOD_MODULE nullptr
#endif
inline std::string ProbeFontA(const char* rel) {
    char exeDir[MAX_PATH];
    GetModuleFileNameA(IMOD_MODULE, exeDir, MAX_PATH);
    char* slash = strrchr(exeDir, '\\');
    if (slash) *slash = 0;
    const char* affixes[] = { "", "\\..", "\\..\\..", "\\..\\..\\.." };
    for (auto& a : affixes) {
        std::string p = std::string(exeDir) + a + "\\" + rel;
        if (GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES) return p;
    }
    char cwd[MAX_PATH];
    if (GetCurrentDirectoryA(MAX_PATH, cwd)) {
        std::string p = std::string(cwd) + "\\" + rel;
        if (GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES) return p;
    }
    return "";
}
inline void SetupFonts() {
    ImGuiIO& io = ImGui::GetIO();
    static const ImWchar ranges[] = { 0x0020, 0x01FF, 0x2010, 0x205F, 0x2190, 0x21FF, 0 };  // Latin-1 + Ext-A + oklar
    std::string sans = ProbeFontA("fonts\\DejaVuSans.ttf");
    if (!sans.empty()) io.Fonts->AddFontFromFileTTF(sans.c_str(), 17.0f, nullptr, ranges);
    else io.Fonts->AddFontDefault();
    std::string mono = ProbeFontA("fonts\\DejaVuSansMono.ttf");
    if (!mono.empty()) io.FontDefault = io.Fonts->AddFontFromFileTTF(mono.c_str(), 15.0f, nullptr, ranges);
    io.Fonts->Build();
}

// —— tema paletleri (üretilen kod ile aynı isimler) ---------------------------
// v7.6: GÖVDELER de burada (inline). Neden: (1) v7.5'e kadar yalnız bildirim
// vardı → GOD OPS/Midnight/AmmoTan seçilince bağlayıcı "undefined reference"
// verirdi; (2) "Panel: YOK" modunda her form penceresi KENDİ ImGui bağlamını
// açar — tema her bağlamda yeniden uygulanabilir olmalı.
void ApplyGodOpsTheme();
void ApplyMidnightSteelTheme();
void ApplyAmmoTanTheme();

// GOD OPS — fosfor yeşili komuta konsolu
inline void ApplyGodOpsTheme() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 3.0f;
    s.FrameRounding = 2.0f;
    s.GrabRounding = 2.0f;
    s.ScrollbarRounding = 3.0f;
    s.TabRounding = 3.0f;
    s.WindowBorderSize = 1.0f;
    s.FrameBorderSize = 1.0f;
    ImVec4* c = s.Colors;
    c[ImGuiCol_Text]                   = ImVec4(0.80f, 1.00f, 0.80f, 1.00f);
    c[ImGuiCol_TextDisabled]           = ImVec4(0.40f, 0.60f, 0.40f, 1.00f);
    c[ImGuiCol_WindowBg]               = ImVec4(0.030f, 0.060f, 0.040f, 0.96f);
    c[ImGuiCol_ChildBg]                = ImVec4(0.040f, 0.080f, 0.050f, 1.00f);
    c[ImGuiCol_PopupBg]                = ImVec4(0.020f, 0.050f, 0.030f, 0.98f);
    c[ImGuiCol_Border]                 = ImVec4(0.25f, 0.55f, 0.30f, 0.60f);
    c[ImGuiCol_BorderShadow]           = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    c[ImGuiCol_FrameBg]               = ImVec4(0.060f, 0.130f, 0.080f, 1.00f);
    c[ImGuiCol_FrameBgHovered]         = ImVec4(0.100f, 0.200f, 0.120f, 1.00f);
    c[ImGuiCol_FrameBgActive]          = ImVec4(0.140f, 0.280f, 0.160f, 1.00f);
    c[ImGuiCol_TitleBg]                = ImVec4(0.040f, 0.090f, 0.050f, 1.00f);
    c[ImGuiCol_TitleBgActive]          = ImVec4(0.070f, 0.150f, 0.090f, 1.00f);
    c[ImGuiCol_TitleBgCollapsed]       = ImVec4(0.030f, 0.060f, 0.040f, 0.60f);
    c[ImGuiCol_MenuBarBg]              = ImVec4(0.040f, 0.080f, 0.050f, 1.00f);
    c[ImGuiCol_ScrollbarBg]            = ImVec4(0.030f, 0.060f, 0.040f, 0.60f);
    c[ImGuiCol_ScrollbarGrab]          = ImVec4(0.180f, 0.380f, 0.220f, 1.00f);
    c[ImGuiCol_ScrollbarGrabHovered]   = ImVec4(0.240f, 0.480f, 0.280f, 1.00f);
    c[ImGuiCol_ScrollbarGrabActive]    = ImVec4(0.300f, 0.600f, 0.340f, 1.00f);
    c[ImGuiCol_CheckMark]              = ImVec4(0.50f, 1.00f, 0.55f, 1.00f);
    c[ImGuiCol_SliderGrab]             = ImVec4(0.320f, 0.640f, 0.360f, 1.00f);
    c[ImGuiCol_SliderGrabActive]       = ImVec4(0.420f, 0.840f, 0.470f, 1.00f);
    c[ImGuiCol_Button]                 = ImVec4(0.090f, 0.190f, 0.110f, 1.00f);
    c[ImGuiCol_ButtonHovered]           = ImVec4(0.140f, 0.280f, 0.160f, 1.00f);
    c[ImGuiCol_ButtonActive]           = ImVec4(0.200f, 0.400f, 0.230f, 1.00f);
    c[ImGuiCol_Header]                 = ImVec4(0.080f, 0.170f, 0.100f, 1.00f);
    c[ImGuiCol_HeaderHovered]           = ImVec4(0.130f, 0.260f, 0.150f, 1.00f);
    c[ImGuiCol_HeaderActive]           = ImVec4(0.180f, 0.360f, 0.210f, 1.00f);
    c[ImGuiCol_Separator]              = ImVec4(0.25f, 0.55f, 0.30f, 0.50f);
    c[ImGuiCol_SeparatorHovered]       = ImVec4(0.350f, 0.700f, 0.400f, 0.78f);
    c[ImGuiCol_SeparatorActive]         = ImVec4(0.450f, 0.900f, 0.500f, 1.00f);
    c[ImGuiCol_ResizeGrip]              = ImVec4(0.25f, 0.55f, 0.30f, 0.25f);
    c[ImGuiCol_ResizeGripHovered]       = ImVec4(0.350f, 0.700f, 0.400f, 0.67f);
    c[ImGuiCol_ResizeGripActive]        = ImVec4(0.450f, 0.900f, 0.500f, 0.95f);
    c[ImGuiCol_Tab]                     = ImVec4(0.070f, 0.150f, 0.090f, 1.00f);
    c[ImGuiCol_TabHovered]              = ImVec4(0.150f, 0.300f, 0.170f, 1.00f);
    c[ImGuiCol_TabSelected]            = ImVec4(0.110f, 0.230f, 0.130f, 1.00f);
    c[ImGuiCol_TabDimmed]              = ImVec4(0.050f, 0.100f, 0.060f, 1.00f);
    c[ImGuiCol_TabDimmedSelected]      = ImVec4(0.080f, 0.170f, 0.100f, 1.00f);
    c[ImGuiCol_PlotLines]               = ImVec4(0.50f, 1.00f, 0.55f, 1.00f);
    c[ImGuiCol_PlotLinesHovered]        = ImVec4(0.70f, 1.00f, 0.75f, 1.00f);
    c[ImGuiCol_PlotHistogram]           = ImVec4(0.320f, 0.640f, 0.360f, 1.00f);
    c[ImGuiCol_PlotHistogramHovered]    = ImVec4(0.420f, 0.840f, 0.470f, 1.00f);
    c[ImGuiCol_TableHeaderBg]           = ImVec4(0.060f, 0.130f, 0.080f, 1.00f);
    c[ImGuiCol_TableBorderStrong]       = ImVec4(0.25f, 0.55f, 0.30f, 0.50f);
    c[ImGuiCol_TableBorderLight]        = ImVec4(0.20f, 0.45f, 0.25f, 0.30f);
    c[ImGuiCol_TextSelectedBg]          = ImVec4(0.180f, 0.400f, 0.220f, 0.45f);
    c[ImGuiCol_DragDropTarget]          = ImVec4(0.450f, 0.900f, 0.500f, 0.90f);
}
// Midnight Steel — koyu çelik mavi
inline void ApplyMidnightSteelTheme() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 6.0f;
    s.FrameRounding = 4.0f;
    s.GrabRounding = 4.0f;
    s.ScrollbarRounding = 6.0f;
    s.TabRounding = 4.0f;
    s.WindowBorderSize = 1.0f;
    ImVec4* c = s.Colors;
    c[ImGuiCol_Text]                   = ImVec4(0.86f, 0.92f, 1.00f, 1.00f);
    c[ImGuiCol_TextDisabled]           = ImVec4(0.48f, 0.55f, 0.66f, 1.00f);
    c[ImGuiCol_WindowBg]               = ImVec4(0.070f, 0.090f, 0.140f, 0.97f);
    c[ImGuiCol_ChildBg]                = ImVec4(0.090f, 0.110f, 0.170f, 1.00f);
    c[ImGuiCol_PopupBg]                = ImVec4(0.050f, 0.070f, 0.120f, 0.98f);
    c[ImGuiCol_Border]                 = ImVec4(0.30f, 0.38f, 0.55f, 0.60f);
    c[ImGuiCol_FrameBg]               = ImVec4(0.120f, 0.150f, 0.230f, 1.00f);
    c[ImGuiCol_FrameBgHovered]         = ImVec4(0.180f, 0.220f, 0.340f, 1.00f);
    c[ImGuiCol_FrameBgActive]          = ImVec4(0.230f, 0.280f, 0.430f, 1.00f);
    c[ImGuiCol_TitleBg]                = ImVec4(0.080f, 0.100f, 0.160f, 1.00f);
    c[ImGuiCol_TitleBgActive]          = ImVec4(0.130f, 0.160f, 0.250f, 1.00f);
    c[ImGuiCol_MenuBarBg]              = ImVec4(0.090f, 0.110f, 0.170f, 1.00f);
    c[ImGuiCol_CheckMark]              = ImVec4(0.55f, 0.75f, 1.00f, 1.00f);
    c[ImGuiCol_SliderGrab]             = ImVec4(0.45f, 0.60f, 0.95f, 1.00f);
    c[ImGuiCol_SliderGrabActive]       = ImVec4(0.60f, 0.75f, 1.00f, 1.00f);
    c[ImGuiCol_Button]                 = ImVec4(0.150f, 0.185f, 0.290f, 1.00f);
    c[ImGuiCol_ButtonHovered]           = ImVec4(0.220f, 0.270f, 0.420f, 1.00f);
    c[ImGuiCol_ButtonActive]           = ImVec4(0.300f, 0.370f, 0.560f, 1.00f);
    c[ImGuiCol_Header]                 = ImVec4(0.140f, 0.170f, 0.260f, 1.00f);
    c[ImGuiCol_HeaderHovered]           = ImVec4(0.200f, 0.240f, 0.380f, 1.00f);
    c[ImGuiCol_HeaderActive]           = ImVec4(0.260f, 0.310f, 0.480f, 1.00f);
    c[ImGuiCol_Tab]                     = ImVec4(0.120f, 0.150f, 0.240f, 1.00f);
    c[ImGuiCol_TabHovered]              = ImVec4(0.230f, 0.280f, 0.440f, 1.00f);
    c[ImGuiCol_TabSelected]             = ImVec4(0.180f, 0.220f, 0.350f, 1.00f);
    c[ImGuiCol_TabDimmed]              = ImVec4(0.100f, 0.120f, 0.190f, 1.00f);
    c[ImGuiCol_TabDimmedSelected]      = ImVec4(0.140f, 0.170f, 0.270f, 1.00f);
    c[ImGuiCol_PlotLines]               = ImVec4(0.55f, 0.75f, 1.00f, 1.00f);
    c[ImGuiCol_PlotHistogram]           = ImVec4(0.45f, 0.60f, 0.95f, 1.00f);
    c[ImGuiCol_TableHeaderBg]           = ImVec4(0.110f, 0.140f, 0.220f, 1.00f);
    c[ImGuiCol_TextSelectedBg]          = ImVec4(0.260f, 0.320f, 0.500f, 0.45f);
}
// Ammo Tan — askeri haki/kum
inline void ApplyAmmoTanTheme() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 2.0f;
    s.FrameRounding = 2.0f;
    s.GrabRounding = 2.0f;
    s.TabRounding = 2.0f;
    s.FrameBorderSize = 1.0f;
    ImVec4* c = s.Colors;
    c[ImGuiCol_Text]                   = ImVec4(0.88f, 0.84f, 0.74f, 1.00f);
    c[ImGuiCol_TextDisabled]           = ImVec4(0.55f, 0.51f, 0.42f, 1.00f);
    c[ImGuiCol_WindowBg]               = ImVec4(0.130f, 0.120f, 0.090f, 0.97f);
    c[ImGuiCol_ChildBg]                = ImVec4(0.160f, 0.150f, 0.110f, 1.00f);
    c[ImGuiCol_PopupBg]                = ImVec4(0.110f, 0.100f, 0.080f, 0.98f);
    c[ImGuiCol_Border]                 = ImVec4(0.45f, 0.42f, 0.30f, 0.70f);
    c[ImGuiCol_FrameBg]               = ImVec4(0.210f, 0.195f, 0.150f, 1.00f);
    c[ImGuiCol_FrameBgHovered]         = ImVec4(0.280f, 0.260f, 0.200f, 1.00f);
    c[ImGuiCol_FrameBgActive]          = ImVec4(0.350f, 0.325f, 0.250f, 1.00f);
    c[ImGuiCol_TitleBg]                = ImVec4(0.170f, 0.155f, 0.120f, 1.00f);
    c[ImGuiCol_TitleBgActive]          = ImVec4(0.240f, 0.220f, 0.170f, 1.00f);
    c[ImGuiCol_MenuBarBg]              = ImVec4(0.170f, 0.155f, 0.120f, 1.00f);
    c[ImGuiCol_CheckMark]              = ImVec4(0.95f, 0.80f, 0.40f, 1.00f);
    c[ImGuiCol_SliderGrab]             = ImVec4(0.750f, 0.640f, 0.360f, 1.00f);
    c[ImGuiCol_SliderGrabActive]       = ImVec4(0.950f, 0.800f, 0.450f, 1.00f);
    c[ImGuiCol_Button]                 = ImVec4(0.230f, 0.215f, 0.165f, 1.00f);
    c[ImGuiCol_ButtonHovered]           = ImVec4(0.320f, 0.295f, 0.220f, 1.00f);
    c[ImGuiCol_ButtonActive]           = ImVec4(0.430f, 0.395f, 0.290f, 1.00f);
    c[ImGuiCol_Header]                 = ImVec4(0.220f, 0.205f, 0.155f, 1.00f);
    c[ImGuiCol_HeaderHovered]           = ImVec4(0.310f, 0.285f, 0.210f, 1.00f);
    c[ImGuiCol_HeaderActive]           = ImVec4(0.400f, 0.365f, 0.270f, 1.00f);
    c[ImGuiCol_Tab]                     = ImVec4(0.200f, 0.185f, 0.140f, 1.00f);
    c[ImGuiCol_TabHovered]              = ImVec4(0.330f, 0.305f, 0.230f, 1.00f);
    c[ImGuiCol_TabSelected]             = ImVec4(0.270f, 0.250f, 0.185f, 1.00f);
    c[ImGuiCol_TabDimmed]              = ImVec4(0.170f, 0.155f, 0.120f, 1.00f);
    c[ImGuiCol_TabDimmedSelected]      = ImVec4(0.220f, 0.205f, 0.155f, 1.00f);
    c[ImGuiCol_PlotLines]               = ImVec4(0.95f, 0.80f, 0.40f, 1.00f);
    c[ImGuiCol_PlotHistogram]           = ImVec4(0.750f, 0.640f, 0.360f, 1.00f);
    c[ImGuiCol_TableHeaderBg]           = ImVec4(0.190f, 0.175f, 0.135f, 1.00f);
    c[ImGuiCol_TextSelectedBg]          = ImVec4(0.400f, 0.365f, 0.270f, 0.45f);
}

} // namespace IMOD
// v7.4: IGOD → IMOD yeniden adlandırma — eski kodunuz (IGOD::g_app->...)
// arıza vermeden derlenmeye devam etsin diye eski ad takma ad olarak kalır:
namespace IGOD = IMOD;
