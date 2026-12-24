# SenkronV71 — IMGUI_GOD_SSSTIER üretimi

Derleme:
  * VS2019: SenkronV71.sln aç (v142, x64/Win32, Unicode)
  * ImGui SDK: %APPDATA%\imgui_sdk (include + lib + src — projeye kopya yok)
    Ayarlar → VC++ Dizinleri otomatik: $(ImGuiSdkRoot)\include, $(ImGuiSdkRoot)\lib
  * MinGW: bash build_mingw.sh

Backend: DirectX 11 | Tema: ImGui Dark
Formlar: Form1 
SENKRON: editördeki her değişiklik otomatik bu klasöre yazılır (Render blokları
güncellenir, işleyici gövdeleriniz korunur). Çift tık = VS'de işleyiciye gider.

Açılış formu: Form1  (editörde form listesinde sağ tık → 'Açılış formu yap')
Pencere modu: Panel: VAR — 'IMOD — Uygulama' paneli içinde yüzen formlar (klasik mod)
Proje turu: EXE - normal uygulama (wWinMain)

Formlar arası geçiş — herhangi bir olay işleyiciden (API adı v7.4: IMOD):
  IMOD::g_app->GotoForm("Form2");   // diğer formları kapatır, Form2'yi açar (geçiş)
  IMOD::g_app->ShowForm("Form2");   // Form2'yi açar (diğerleri açık kalır)
  IMOD::g_app->HideForm("Form1");   // Form1'i gizler — DURUM HATIRLANIR (TextBox yazısı kalır)
  IMOD::g_app->CloseForm("Form2");  // Form2'yi TAM kapatır — tekrar açınca SIFIRLANIR
                                      // (TextBox'a yazdığın silinir, OnLoad yeniden çalışır)
  (Panel: YOK — form penceresindeki küçük X düğmesi de CloseForm ile AYNI işi yapar)

Find("Form2") → FormBase* DÖNER (işaretçi/pointer — integer DEĞİL!):
  // 1) Formun kendi tipine çevirip kontrollere eriş (asıl kullanım):
  Form2* f2 = (Form2*)IMOD::g_app->Find("Form2");
  if (f2) {
      f2->textBox1.Value = u8"Form1'den mesaj";  // Form2'deki TextBox'a yaz
      f2->textBox1.InitBuf = false;               // (yazı hemen yansısın)
      strcpy(f2->textBox1.Buf, "...");           // ya da buffer'ı doğrudan
      f2->button1_Click();                        // Form2'nin olayını çağır
  }
  // 2) Tip dönüşümü yapmadan temel işlemler:
  IMOD::FormBase* fb = IMOD::g_app->Find("Form2");
  if (fb) { fb->Show(); fb->Hide(); fb->Close(); }
