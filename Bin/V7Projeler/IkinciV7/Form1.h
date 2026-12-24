// Form1.h — IMGUI_GOD_SSSTIER editöründen ÜRETİLDİ
#pragma once
#include "Global.h"

struct Form1 : IMOD::FormBase {
    // button1 : Button — tasarım: Merhaba V7
    IMOD::InputText textBox1;   // tasarım: Yazı
    void button1_Click();   // button1: Tıklandığında
    void button1_Hovered();   // button1: Fare üstüne gelince
    void button1_Held();   // button1: Basılı tutulunca
    void textBox1_TextChanged();   // textBox1: Yazı değişince
    void textBox1_EnterPressed();   // textBox1: Enter'a basılınca
    void OnLoad() override;
    void Reset() override;   // v7.4: CloseForm çağırır — tasarım durumuna döner
    Form1();
    ~Form1() override;   // vtable bu TU'da bağlanır
    void Render() override;
};
