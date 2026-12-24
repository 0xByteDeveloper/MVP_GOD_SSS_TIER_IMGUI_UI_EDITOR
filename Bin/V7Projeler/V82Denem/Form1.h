// Form1.h — IMGUI_GOD_SSSTIER editöründen ÜRETİLDİ
#pragma once
#include "Global.h"

struct Form1 : IMOD::FormBase {
    void OnLoad() override;
    void Reset() override;   // v7.4: CloseForm çağırır — tasarım durumuna döner
    Form1();
    ~Form1() override;   // vtable bu TU'da bağlanır
    void Render() override;
};
