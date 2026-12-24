// Form1.cpp — IMGUI_GOD_SSSTIER editöründen ÜRETİLDİ
// SENKRON: Render() editör tarafından yeniden üretilir; işleyici
// gövdeleri (aşağıda) SİZİNDİR — editör asla üzerine yazmaz.
#include "Form1.h"

//== IMGOD:INIT-BEGIN (editör üretimi — elle değiştirmeyin)
void Form1::Render() {
    ImGui::SetNextWindowSize(ImVec2(430, 460), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(u8"Form1", nullptr, 0)) { ImGui::End();
        return; }
    ImGui::SetCursorPos(ImVec2(64, 80));
    if (ImGui::Button(u8"TiklaBeni##button1", ImVec2(120, 28))) button1_Click();
    ImGui::SetCursorPos(ImVec2(60, 130));
    if (combo1.Draw()) combo1_SelectionChanged();
    ImGui::End();
}
//== IMGOD:INIT-END

//== IMGOD:HANDLERS-BEGIN
void Form1::button1_Click() {
    // TODO: button1 → Click (Tıklandığında) — kodunuzu yazın
}

void Form1::button1_Hovered() {
    // TODO: button1 → Hovered (Fare üstüne gelince) — kodunuzu yazın
}

void Form1::button1_Held() {
    // TODO: button1 → Held (Basılı tutulunca) — kodunuzu yazın
}

void Form1::combo1_SelectionChanged() {
    // TODO: combo1 → SelectionChanged (Seçim değişince) — kodunuzu yazın
}

//== IMGOD:HANDLERS-END

Form1::Form1() {
    combo1.Text = u8"##combo1";
    combo1.Items = { u8"Seçenek 1", u8"Seçenek 2", u8"Seçenek 3" };
    combo1.Selected = 0;
    combo1.Width = 200;
    combo1.Height = 21;
}
Form1::~Form1() {}
void Form1::Reset() {
    combo1.Text = u8"##combo1";
    combo1.Items = { u8"Seçenek 1", u8"Seçenek 2", u8"Seçenek 3" };
    combo1.Selected = 0;
    combo1.Width = 200;
    combo1.Height = 21;
}
void Form1::OnLoad() {
    // TODO: form yüklendiğinde çalışacak kod
}
