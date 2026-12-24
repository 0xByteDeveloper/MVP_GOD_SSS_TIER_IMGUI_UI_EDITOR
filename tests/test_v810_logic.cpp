// ============================================================================
//  test_v810_logic.cpp — v8.10 doğrulamaları
//   ÇOKLU KILAVUZ + MERKEZ ERİŞİMİ — kullanıcı:
//   "aynı boyutlardaki butonlarda tek çizgi gözüküyor — yataydaysa hem ÜST
//    hem ALT, dikeydeyse hem SOL hem SAĞ çizgi görünsün" +
//   "otomatik eşitleme x/y'ye değil ORTAYA da olsun — label yazısı ile button
//    yazısı aynı hatta görünsün, yakınlarına sürükleyince devreye girsin."
//
//   A) Dirs(): ölü bölge + BİRİNCİL EKSEN — saf dikey sürükleme yönlü KALIR
//      (v8.9 yön kuralı korunur); yatay sürüklemedeki dikey kayma kenar
//      dayatmaz → merkez Y hizası (metin↔metin) devreye girebilir.
//   B) Collect() eş boyut YAN YANA: üst+alt çizgilerin İKİSİ de görünür;
//      merkez hattı bastırılır (tam ortadan geçer — gürültü).
//   C) Collect() eş boyut ALT ÜSTE: sol+sağ çizgilerin İKİSİ de görünür.
//   D) Collect() label↔button (boy farkı): merkez hattı TEK çizgi; label
//      yazısı ile button yazısı aynı hatta (kullanıcı senaryosu).
//   E) Collect() karışık: bir hedeften kenar + ötekiden merkez → merkez
//      KORUNUR (bastırma yalnız İKİ kenar birdense).
//   F) Collect() form kenarı: çizgi form boyunca uzanır.
//   G) Collect() aday yok → çizgi yok (regresyon guard).
//   H) Calc v8.9 yön kuralı yerinde (dirY=+1 → alt kenar).
//   I) Editör kaynağı entegrasyonu (canvas.cpp + ui_editor.cpp + snap.h).
// ============================================================================
#include "../src/snap.h"
#include <cstdio>
#include <cmath>
#include <string>

static int g_pass = 0, g_fail = 0;
static void ck(const char* msg, bool ok) {
    if (ok) { printf("  [PASS] %s\n", msg); g_pass++; }
    else    { printf("  [FAIL] %s\n", msg); g_fail++; }
}
static bool FEQ(float a, float b) { return std::fabs(a - b) < 0.01f; }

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
    using namespace snap;

    // Sahne hedefi: 120x34 @ (100,60) → 100..220 × 60..94 (merkez 160, 77)
    Rect tg1{ 100, 60, 220, 94 };

    printf("== A) Dirs(): ölü bölge + BİRİNCİL EKSEN kuralı ==\n");
    {
        int dx = 9, dy = 9;
        Dirs(0, 0, &dx, &dy);           ck("hareketsiz → (0,0)", dx == 0 && dy == 0);
        Dirs(1.0f, 0, &dx, &dy);        ck("ölü bölge içi (1 px) → yön YOK", dx == 0 && dy == 0);
        Dirs(-2.0f, 0, &dx, &dy);       ck("sola net hareket → dirX=-1", dx == -1 && dy == 0);
        Dirs(0, -38.0f, &dx, &dy);
        ck("saf DİKEY sürükleme yönlü KALIR (v8.9: yukarı→üst)", dx == 0 && dy == -1);
        Dirs(0, 42.0f, &dx, &dy);
        ck("saf dikey AŞAĞI yönlü kalır (v8.9: aşağı→alt)", dx == 0 && dy == 1);
        Dirs(197.0f, 20.0f, &dx, &dy);
        ck("yatay BASKIN (197 vs 20) → Y serbest — merkez Y erişilir",
           dx == 1 && dy == 0);
        Dirs(140.0f, 17.0f, &dx, &dy);
        ck("label'i butonun yanına sürükleme (140 vs 17) → Y serbest",
           dx == 1 && dy == 0);
        Dirs(20.0f, 60.0f, &dx, &dy);
        ck("dikey BASKIN (60 vs 20) → X serbest", dx == 0 && dy == 1);
        Dirs(30.0f, 30.0f, &dx, &dy);
        ck("çapraz (30,30) → iki eksen de yönlü", dx == 1 && dy == 1);
        Dirs(100.0f, 51.0f, &dx, &dy);
        ck("baskınlık YOK (100 < 2x51) → iki eksen yönlü", dx == 1 && dy == 1);
        Dirs(100.0f, 49.0f, &dx, &dy);
        ck("baskınlık VAR (100 >= 2x49) → Y serbest", dx == 1 && dy == 0);
    }

    printf("== B) eş boyut YAN YANA: ÜST+ALT çizgilerin İKİSİ ==\n");
    {
        // grup 120x34, ara konumda üst -2 / alt -2 / merkez -2 (üçlü eşit;
        // merkez öncelikle kazanır → dy=-2 → üst 60, alt 94, merkez 77)
        Rect g{ 300, 62, 420, 96 };
        Result r = Calc(g, &tg1, 1, 430, 460, 6.0f, 0, 0);
        ck("kazanan merkez (beraberlikte merkez önceliği): dy=-2",
           r.gy.active && FEQ(r.dy, -2.0f));
        Rect gs{ 300, 60, 420, 94 };                    // düzeltme UYGULANMIŞ
        GuideSet gx, gy;
        Collect(gs, &tg1, 1, 430, 460, 0.75f, gx, gy);
        ck("ÜST çizgi aktif ve y=60'da", gy.e[0].active && FEQ(gy.e[0].pos, 60.0f));
        ck("ALT çizgi aktif ve y=94'te", gy.e[2].active && FEQ(gy.e[2].pos, 94.0f));
        ck("merkez hattı BASTIRILDI (iki kenar zaten çizili)",
           !gy.e[1].active);
        ck("üst çizgi uzanımı grup∪hedef (x 100..420)",
           FEQ(gy.e[0].from, 100.0f) && FEQ(gy.e[0].to, 420.0f));
        ck("alt çizgi uzanımı grup∪hedef (x 100..420)",
           FEQ(gy.e[2].from, 100.0f) && FEQ(gy.e[2].to, 420.0f));
        ck("X ekseninde çizgi yok (uzak)", !gx.e[0].active && !gx.e[1].active && !gx.e[2].active);
    }

    printf("== C) eş boyut ALT ÜSTE: SOL+SAĞ çizgilerin İKİSİ ==\n");
    {
        Rect tg{ 80, 240, 200, 268 };                    // 120x28 @ (80,240)
        Rect g { 80, 200, 200, 228 };                   // aynı genişlik, üstünde
        GuideSet gx, gy;
        Collect(g, &tg, 1, 430, 460, 0.75f, gx, gy);
        ck("SOL çizgi aktif ve x=80'de", gx.e[0].active && FEQ(gx.e[0].pos, 80.0f));
        ck("SAĞ çizgi aktif ve x=200'de", gx.e[2].active && FEQ(gx.e[2].pos, 200.0f));
        ck("merkez hattı BASTIRILDI", !gx.e[1].active);
        ck("sol çizgi uzanımı grup∪hedef (y 200..268)",
           FEQ(gx.e[0].from, 200.0f) && FEQ(gx.e[0].to, 268.0f));
        ck("Y ekseninde çizgi yok", !gy.e[0].active && !gy.e[1].active && !gy.e[2].active);
    }

    printf("== D) label↔button ORTAYA (ortaya) hizası — metin aynı hatta ==\n");
    {
        // button 120x34 @ (240,60) → merkez y=77; label 60x18 → merkez 77
        // (üst 68 / alt 86 → ikisi de eşik DIŞI; yalnız merkez adayı var)
        Rect btn{ 240, 60, 360, 94 };
        Rect lbl{ 150, 68, 210, 86 };
        Result r = Calc(lbl, &btn, 1, 430, 460, 6.0f, 0, 0);
        ck("merkez-merkez yapışması: dy=0, kılavuz y=77",
           r.gy.active && FEQ(r.dy, 0.0f) && FEQ(r.gy.pos, 77.0f));
        GuideSet gx, gy;
        Collect(lbl, &btn, 1, 430, 460, 0.75f, gx, gy);
        ck("TEK çizgi: merkez hattı y=77 (turuncu)",
           gy.e[1].active && FEQ(gy.e[1].pos, 77.0f) &&
           !gy.e[0].active && !gy.e[2].active);
        ck("merkez hattı label'ı VE buttonu kapsar (x 150..360)",
           FEQ(gy.e[1].from, 150.0f) && FEQ(gy.e[1].to, 360.0f));
        ck("X ekseninde çizgi yok", !gx.e[0].active && !gx.e[1].active && !gx.e[2].active);
    }

    printf("== E) karışık: kenar (A'dan) + merkez (B'den) → merkez KORUNUR ==\n");
    {
        Rect A{ 100, 60, 220, 140 };        // üst 60 (grup üstüyle eş), h uzun
        Rect B{ 400, 62, 520, 92 };         // merkez 77 (grup merkeziyle eş)
        Rect g{ 300, 60, 420, 94 };        // üst 60, merkez 77, alt 94
        Rect tv[2] = { A, B };
        GuideSet gx, gy;
        Collect(g, tv, 2, 430, 460, 0.75f, gx, gy);
        ck("üst çizgi (A'dan) y=60", gy.e[0].active && FEQ(gy.e[0].pos, 60.0f));
        ck("merkez hattı (B'den) y=77 — iki kenar yoksa bastırılmaz",
           gy.e[1].active && FEQ(gy.e[1].pos, 77.0f));
        ck("alt çizgi YOK (kimseyle eşleşmiyor)", !gy.e[2].active);
        ck("üst çizgi uzanımı A'yı da kapsar (x 100..420)",
           FEQ(gy.e[0].from, 100.0f) && FEQ(gy.e[0].to, 420.0f));
        ck("merkez hattı B'yi de kapsar (x 300..520)",
           FEQ(gy.e[1].from, 300.0f) && FEQ(gy.e[1].to, 520.0f));
    }

    printf("== F) form kenarı: çizgi form boyunca uzanır ==\n");
    {
        Rect g0{ 360, 300, 427, 340 };                 // sağ kenar formW'ye 3 px
        Result r = Calc(g0, nullptr, 0, 430, 460, 6.0f, 0, 0);
        ck("form sağ kenarına yapışma: dx=+3", r.gx.active && FEQ(r.dx, 3.0f));
        Rect gs{ 363, 300, 430, 340 };                 // uygulanmış
        GuideSet gx, gy;
        Collect(gs, nullptr, 0, 430, 460, 0.75f, gx, gy);
        ck("sağ kenar çizgisi x=430'da", gx.e[2].active && FEQ(gx.e[2].pos, 430.0f));
        ck("form kenarı çizgisi form boyunca (y 0..460)",
           FEQ(gx.e[2].from, 0.0f) && FEQ(gx.e[2].to, 460.0f));
        ck("başka çizgi yok", !gx.e[0].active && !gx.e[1].active &&
           !gy.e[0].active && !gy.e[1].active && !gy.e[2].active);
    }

    printf("== G) aday yok → çizgi yok (regresyon) ==\n");
    {
        Rect g{ 300, 300, 360, 340 };                  // her şey > 0.75 px uzak
        GuideSet gx, gy;
        Collect(g, &tg1, 1, 430, 460, 0.75f, gx, gy);
        ck("tüm çizgiler kapalı", !gx.e[0].active && !gx.e[1].active && !gx.e[2].active &&
           !gy.e[0].active && !gy.e[1].active && !gy.e[2].active);
    }

    printf("== H) v8.11: en yakın kazanır — yön yalnız BERABERLİKTE (regresyon) ==\n");
    {
        // v8.9'da burada "yön kenarı KESİN kazanır" denen konum vardı
        // (aşağı → alt +4, yukarı → üst -2). v8.11'de kullanıcı ORTA ara
        // durağı istedi: EN YAKIN kazanır (burada merkez, +1) — yön yalnız
        // BERABERLİKLERİ çözer (bkz. test_v811_logic A/B, test_v89_logic A/B).
        Rect t89{ 100, 50, 200, 80 };                // v8.9 senaryo hedefi (30 px)
        Rect g{ 300, 52, 360, 76 };                  // üst -2, merkez +1, alt +4
        Result rD = Calc(g, &t89, 1, 430, 460, 6.0f, 0, +1);
        ck("AŞAĞI sürükleme → EN YAKIN aday: merkez (dy=+1, çizgi y=65)",
           rD.gy.active && FEQ(rD.dy, 1.0f) && FEQ(rD.gy.pos, 65.0f));
        Result rU = Calc(g, &t89, 1, 430, 460, 6.0f, 0, -1);
        ck("YUKARI sürükleme → yine EN YAKIN: merkez (dy=+1, çizgi y=65)",
           rU.gy.active && FEQ(rU.dy, 1.0f) && FEQ(rU.gy.pos, 65.0f));
    }

    printf("== I) Editör kaynağı — v8.10 entegrasyonu ==\n");
    ck("canvas.cpp: snap::Dirs çağrısı (ölü bölge + birincil eksen)",
       HAS("src/canvas.cpp", "snap::Dirs(d.x, d.y, &dirX, &dirY);"));
    ck("canvas.cpp: snap::Collect çağrısı (çoklu kılavuz)",
       HAS("src/canvas.cpp", "snap::Collect(gs,"));
    ck("canvas.cpp: çizim döngüsü 3 tür (kenar/merkez/kenar)",
       HAS("src/canvas.cpp", "for (int k = 0; k < 3; ++k)"));
    ck("canvas.cpp: merkez hattı TURUNCU, kenarlar MAVİ",
       HAS("src/canvas.cpp", "IM_COL32(255, 170, 60, 235)") &&
       HAS("src/canvas.cpp", "IM_COL32(60, 180, 255, 235)"));
    ck("canvas.cpp: GetSnapGuides kancası",
       HAS("src/canvas.cpp", "void GetSnapGuides(snap::GuideSet* gx, snap::GuideSet* gy)"));
    ck("canvas.h: GetSnapGuides bildirimi + snap.h dahil",
       HAS("src/canvas.h", "GetSnapGuides") && HAS("src/canvas.h", "snap.h"));
    ck("ui_editor.cpp: snaplines selftest komutu",
       HAS("src/ui_editor.cpp", "cmd == \"snaplines\""));
    ck("snap.h: Dirs + Collect saf fonksiyonları",
       HAS("src/snap.h", "inline void Dirs(") && HAS("src/snap.h", "inline void Collect("));
    ck("snap.h: eş boyutta merkez hattı baskısı",
       HAS("src/snap.h", "outGx.e[1].active = false") && HAS("src/snap.h", "outGy.e[1].active = false"));
    ck("snap.h: v8.10 sürüm notu", HAS("src/snap.h", "v8.10"));
    ck("canvas.cpp: v8.10 BİRİNCİL EKSEN açıklaması",
       HAS("src/canvas.cpp", "B\304\260R\304\260NC\304\260L EKSEN"));

    printf("\nSONUC: %d PASS, %d FAIL\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
