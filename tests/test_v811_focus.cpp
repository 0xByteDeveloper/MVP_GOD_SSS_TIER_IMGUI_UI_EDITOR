// ============================================================================
//  test_v811_focus.cpp — v8.11 ODAK doğrulamaları (Ctrl+Z / Ctrl+Y)
//   Kullanıcı: "ctrl+Z ctrl+y yaparken SON DEĞİŞEN NESNE focused olmalı fakat
//   o form'u focused yapıyo; eğer form'u değiştirmiş olsam formu focused
//   yapabilirdin."
//
//   A) Sürükleme geri alımı → odak TAŞINAN nesne (form DEĞİL) + konum geri döner
//   B) Yinele → odak yine AYNI nesne + konum ileri döner
//   C) Form boyutu geri alımı → odak FORM (kullanıcı izni)
//   D) Silme geri alımı → SİLENEN nesne DÖNER ve odak ONDA
//   E) Çoklu taşıma geri alımı → değişen İKİSİ de seçili (grup bağlamı)
//   F) Özellik değişimi geri alımı → odak DEĞİŞEN nesne
//   G) Ad değişimi geri alımı → eski ad geri + odak o nesnede
//   H) No-op geri alma (değişiklik yok) → seçim OLDUĞU GİBİ korunur
//   I) Editör kaynağı entegrasyonu (model.cpp + ui_editor.cpp kancaları)
//
//   NOT: her senaryo TAZE yerel Model ile çalışır — ad sayacı ve yığın
//   senaryolar arası sızmaz; "button1"/"button2" adları kesinleşir.
// ============================================================================
#include "../src/model.h"
#include "../src/imgod.h"
#include "../src/catalog.h"
#include <cstdio>
#include <string>

static int g_pass = 0, g_fail = 0;
static void ck(const char* msg, bool ok) {
    if (ok) { printf("  [PASS] %s\n", msg); g_pass++; }
    else    { printf("  [FAIL] %s\n", msg); g_fail++; }
}

static std::string SLURP(const std::string& f) {
    std::string t;
    FILE* fp = fopen(f.c_str(), "rb");
    if (!fp) return "";
    char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, fp)) > 0) t.append(buf, n);
    fclose(fp);
    return t;
}
static bool HAS(const std::string& f, const std::string& needle) {
    return SLURP(f).find(needle) != std::string::npos;
}

int main() {
    g_catalog.LoadBuiltin();   // editör açılışındaki katalog kurulumu (Add 'Button' bulsun)
    Model m;   // yerel taze model — global g_model'den bağımsız

    printf("== A) Sürükleme geri alımı → odak TAŞINAN nesne ==\n");
    {
        Ctrl* b1 = m.Add("Button", 40, 40);
        Ctrl* b2 = m.Add("Button", 240, 40);
        m.SelectOnly(b1);
        m.PushUndo();                        // canvas gövde sürüklemesi gibi
        b1->x = 100; b1->y = 80;             // ...ve "sürükleme"
        (void)b2;
        bool ok = m.Undo();
        Ctrl* n1 = m.FindByName("button1");
        ck("geri al çalıştı", ok);
        ck("odak button1'de (form DEĞİL — kullanıcının asıl şikâyeti)",
           !m.formSelected && m.Primary() && m.Primary()->name == "button1");
        ck("button1 konumu geri döndü (40,40)", n1 && n1->x == 40 && n1->y == 40);
    }

    printf("== B) Yinele (Ctrl+Y) → odak yine AYNI nesne ==\n");
    {
        bool ok = m.Redo();
        Ctrl* n1 = m.FindByName("button1");
        ck("yinele çalıştı", ok);
        ck("button1 ileri döndü (100,80) VE odak button1'de",
           n1 && n1->x == 100 && n1->y == 80 &&
           !m.formSelected && m.Primary() && m.Primary()->name == "button1");
        // temizle: tekrar geri al (sonraki senaryolar temiz yığınla başlasın)
        m.Undo();
    }

    printf("== C) Form boyutu geri alımı → odak FORM ==\n");
    {
        m.formW = 430; m.formH = 460;
        m.SelectOnly(m.FindByName("button1"));   // nesne seçiliyken...
        m.PushUndo();
        m.formW = 500; m.formH = 560;            // ...formu boyutlandırdım
        bool ok = m.Undo();
        ck("geri al çalıştı", ok);
        ck("form boyutu geri döndü (430x460)", m.formW == 430 && m.formH == 460);
        ck("FORM değiştiği için odak FORM'dA (kullanıcı izni: 'formu "
           "değiştirmiş olsam formu focused yapabilirdin')", m.formSelected);
    }

    printf("== D) Silme geri alımı → silinen DÖNER ve odak ONDA ==\n");
    {
        Ctrl* b2 = m.FindByName("button2");
        m.SelectOnly(b2);
        m.PushUndo();
        m.DeleteList(m.ValidSelection());
        ck("button2 silindi", m.FindByName("button2") == nullptr);
        bool ok = m.Undo();
        Ctrl* r2 = m.FindByName("button2");
        ck("geri al çalıştı ve button2 geri geldi", ok && r2);
        ck("odak DÖNEN button2'de (son değişen nesne = silinen)",
           r2 && !m.formSelected && m.Primary() && m.Primary()->name == "button2");
    }

    printf("== E) Çoklu taşıma geri alımı → değişen İKİSİ de seçili ==\n");
    {
        Ctrl* b1 = m.FindByName("button1");
        Ctrl* b2 = m.FindByName("button2");
        m.SelectOnly(b1); m.AddSel(b2);          // grup seçimi
        m.PushUndo();
        b1->x += 30; b2->x += 30;                // grup sürüklemesi
        bool ok = m.Undo();
        ck("geri al çalıştı", ok);
        bool both = m.selList.size() == 2 && m.IsSelected(m.FindByName("button1"))
                    && m.IsSelected(m.FindByName("button2"));
        ck("odak değişen grubun İKİSİNDE de (bağlam korunur)", both);
    }

    printf("== F) Özellik değişimi geri alımı → odak değişen nesne ==\n");
    {
        Ctrl* b2 = m.FindByName("button2");
        m.SelectForm();                            // odak formda olsun...
        m.PushUndo();
        b2->props["Text"] = "Merhaba";             // ...ama button2'yi değiştirdim
        bool ok = m.Undo();
        ck("geri al çalıştı", ok);
        ck("odak button2'de (Text değişen nesne)",
           !m.formSelected && m.Primary() && m.Primary()->name == "button2");
    }

    printf("== G) Ad değişimi geri alımı → eski ad geri + odak ==\n");
    {
        Ctrl* b1 = m.FindByName("button1");
        m.SelectOnly(b1);
        m.PushUndo();
        m.Rename(b1, "buttonX");
        ck("ad değişti (buttonX)", m.FindByName("buttonX") != nullptr &&
                                   m.FindByName("button1") == nullptr);
        bool ok = m.Undo();
        Ctrl* old = m.FindByName("button1");
        ck("geri al çalıştı ve eski ad döndü", ok && old);
        ck("odak eski adlı button1'de",
           old && !m.formSelected && m.Primary() && m.Primary()->name == "button1");
    }

    printf("== H) No-op geri alma → seçim OLDUĞU GİBİ korunur ==\n");
    {
        Ctrl* b2 = m.FindByName("button2");
        m.SelectOnly(b2);
        m.PushUndo();                              // değişiklik YAPILMADI
        bool ok = m.Undo();
        ck("geri al çalıştı", ok);
        ck("fark yoktu → seçim button2'de KALDI (forma düşmez)",
           !m.formSelected && m.Primary() && m.Primary()->name == "button2");
    }

    printf("== I) Editör kaynağı — odak entegrasyonu ==\n");
    ck("model.cpp: Undo/Redo içinde FocusChangedBetween çağrısı",
       HAS("src/model.cpp", "FocusChangedBetween(cur, js)"));
    ck("model.cpp: seçim isimle korunur (RestoreSelectionNames(keepSel))",
       HAS("src/model.cpp", "RestoreSelectionNames(keepSel)"));
    ck("ui_editor.cpp: Ctrl+Z kısayolu hâlâ g_model.Undo()",
       HAS("src/ui_editor.cpp", "g_model.Undo();"));
    ck("ui_editor.cpp: Ctrl+Y kısayolu hâlâ g_model.Redo()",
       HAS("src/ui_editor.cpp", "g_model.Redo();"));
    ck("ui_editor.cpp: selfocus kancası (FOCUS:FORM / FOCUS:<ad>)",
       HAS("src/ui_editor.cpp", "cmd == \"selfocus\""));

    printf("\nSONUC: %d PASS, %d FAIL\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
