// Form1.cpp — IMGUI_GOD_SSSTIER editöründen ÜRETİLDİ
// SENKRON: Render() editör tarafından yeniden üretilir; işleyici
// gövdeleri (aşağıda) SİZİNDİR — editör asla üzerine yazmaz.
#include "Form1.h"

//== IMGOD:INIT-BEGIN (editör üretimi — elle değiştirmeyin)
void Form1::Render() {
    ImGui::SetNextWindowSize(ImVec2(430, 460), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(u8"Form1", nullptr, 0)) { ImGui::End();
        return; }
    ImGui::End();
}
//== IMGOD:INIT-END

//== IMGOD:HANDLERS-BEGIN
//== IMGOD:HANDLERS-END

Form1::Form1() {
}
Form1::~Form1() {}
void Form1::Reset() {
    // (formda durumlu nesne yok — sıfırlanacak bir şey de yok)
}
void Form1::OnLoad() {
    // TODO: form yüklendiğinde çalışacak kod
}
