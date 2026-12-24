// Form1.cpp — IMGUI_GOD_SSSTIER editöründen ÜRETİLDİ
// SENKRON: Render() editör tarafından yeniden üretilir; işleyici
// gövdeleri (aşağıda) SİZİNDİR — editör asla üzerine yazmaz.
#include "Form1.h"

//== IMGOD:INIT-BEGIN (editör üretimi — elle değiştirmeyin)
void Form1::Render() {
    ImGui::SetNextWindowSize(ImVec2(430, 520), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(u8"Form1", nullptr, 0)) { ImGui::End();
        return; }
    ImGui::SetCursorPos(ImVec2(60, 80));
    if (ImGui::Button(u8"Merhaba V7##button1", ImVec2(120, 28))) button1_Click();
    ImGui::SetCursorPos(ImVec2(60, 130));
    if (textBox1.Draw()) textBox1_TextChanged();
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

void Form1::textBox1_TextChanged() {
    // TODO: textBox1 → TextChanged (Yazı değişince) — kodunuzu yazın
}

void Form1::textBox1_EnterPressed() {
    // TODO: textBox1 → EnterPressed (Enter'a basılınca) — kodunuzu yazın
}

//== IMGOD:HANDLERS-END

Form1::Form1() {
    textBox1.Text = u8"##textBox1";
    textBox1.Value = u8"";
    textBox1.Hint = u8"";
    textBox1.Password = false;
    textBox1.ReadOnly = false;
    textBox1.Width = 200;
    textBox1.Height = 0;
}
Form1::~Form1() {}
void Form1::Reset() {
    textBox1.Text = u8"##textBox1";
    textBox1.Value = u8"";
    textBox1.Hint = u8"";
    textBox1.Password = false;
    textBox1.ReadOnly = false;
    textBox1.Width = 200;
    textBox1.Height = 0;
    textBox1.InitBuf = false;   // buffer yeniden dolar (Value'dan)
}
void Form1::OnLoad() {
    // TODO: form yüklendiğinde çalışacak kod
}
