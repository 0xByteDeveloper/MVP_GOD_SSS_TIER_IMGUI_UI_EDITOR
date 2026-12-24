// ============================================================================
//  test_v89_logic.cpp — v8.9 doğrulamaları
//   SNAPLINE YÖN KURALI — kullanıcı: "bazı objeler alt kenara, bazı objeler
//   üst kenarına göre hizalıyordu; bu eşit olmalı — yukarı sürüklüyorsam
//   yukarı kenar, aşağı sürüklüyorsam aşağı kenar gibi. Bu konuda eşitsizlik
//   ve eksiklik var, düzelt."
//
//   KÖK NEDEN (v8.8): üst/alt/merkez adayları arasından SALT EN YAKIN
//   kazanıyordu. Boyları biraz farklı nesnelerde (Δh ≤ 12 px) aynı bölgede
//   üst/alt/merkezin ÜÇÜ birden eşik içinde kalıyor; 1 px'lik fare oynaması
//   kazanan kenarı üst↔merkez↔alt arasında ZIPLATIYORDU ("bazı objeler alt
//   kenara, bazıları üst kenara" hissi tam olarak buydu).
//
//   v8.9 KURALI: sürükleme YÖNÜ (eksen başına net fare deltası) kenarı
//   seçtirir — yukarı → ÜST, aşağı → ALT, sola → SOL, sağa → SAĞ kenar
//   eşiği içindeyse KESİN kazanır (merkez/öteki kenar daha yakın olsa bile).
//   Yön kenarı hiçbir hedefte yakında değilse v8.8 "en yakın" düşüşü
//   (x2 senaryosu korunur: sağa sürüklerken sol kenar hizalanabilir).
//
//   A) Yön kenarı baskınlığı (Y): belirsiz bölgede yukarı→üst, aşağı→alt
//   B) AYNI konum + TERS yön → TERS kenar (kullanıcının "eşitlik" talebi)
//   C) Düşüş: yön kenarı eşik dışı → en yakın aday (v8.8/x2 korunur)
//   D) Hareketsiz eksen (dir=0) → saf v8.8 "en yakın kazanır"
//   E) ZIPLAMA YOK: tek yönlü sürükleme boyunca kazanan kenar SABİT
//      (v8.8'deki üst→merkez→alt salınımı belgelenir ve yok edilir)
//   F) X ekseni aynası (sola→sol, sağa→sağ)
//   G) Form kenarı da yön kuralına uyar + düşüş
//   H) Aday yoksa yapışma yok (regresyon guard)
//   I) Editör kaynağı entegrasyonu (canvas.cpp yön hesaplar + snap::Calc'e
//      geçirir; snap.h v8.9; v8.8 imzaları yerinde)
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

    // Sahne: hedef 100..200 × 50..80 (100×30; merkez x=150, y=65)
    Rect tg1{ 100, 50, 200, 80 };
    // Grup: 60×24 — hedeften 6 px kısa (kullanıcının "eşitsizlik" bölgesi:
    // üst/alt/merkez adaylarının HEPSİ eşik içinde kalabiliyor)

    printf("== A) Yön kenarı BASKIN (belirsiz bölge; hepsi ≤6 px içinde) ==\n");
    float dyUp = 0, dyDown = 0;
    float posUp = 0, posDown = 0;
    {
        Rect g{ 300, 52, 360, 76 };   // üst -2, alt +4, merkez +1 — üçü de içinde
        Result rUp    = Calc(g, &tg1, 1, 430, 460, 6.0f, 0, -1);   // YUKARI
        Result rDown  = Calc(g, &tg1, 1, 430, 460, 6.0f, 0, +1);   // AŞAĞI
        Result rStill = Calc(g, &tg1, 1, 430, 460, 6.0f, 0,  0);   // hareketsiz
        dyUp = rUp.dy; dyDown = rDown.dy;
        posUp = rUp.gy.pos; posDown = rDown.gy.pos;
        ck("YUKARI sürükleme → ÜST kenar kazanır (dy=-2, çizgi y=50)",
           rUp.gy.active && FEQ(rUp.dy, -2.0f) && FEQ(rUp.gy.pos, 50.0f));
        ck("AŞAĞI sürükleme → ALT kenar kazanır (dy=+4, çizgi y=80)",
           rDown.gy.active && FEQ(rDown.dy, 4.0f) && FEQ(rDown.gy.pos, 80.0f));
        ck("hareketsiz eksen → v8.8: en yakın (merkez, dy=+1, çizgi y=65)",
           rStill.gy.active && FEQ(rStill.dy, 1.0f) && FEQ(rStill.gy.pos, 65.0f));
    }

    printf("== B) EŞİTLİK: aynı konum, ters yön → ters kenar ==\n");
    ck("yukarı ≠ aşağı sonucu (kural yönü izliyor)", !FEQ(dyUp, dyDown) && !FEQ(posUp, posDown));
    ck("yukarı→üst(50), aşağı→alt(80) — kullanıcının istediği eşitlik",
       FEQ(posUp, 50.0f) && FEQ(posDown, 80.0f));

    printf("== C) Düşüş: yön kenarı eşik DIŞI → v8.8 en yakın (x2 korunur) ==\n");
    {
        Rect g{ 300, 60, 360, 84 };   // üst -10 (DIŞ), alt -4 (iç), merkez -7 (DIŞ)
        Result r = Calc(g, &tg1, 1, 430, 460, 6.0f, 0, -1);   // yukarı sürüklüyoruz
        ck("üst kenar uzak → tek yakın çizgi ALT kenara yapışır (dy=-4)",
           r.gy.active && FEQ(r.dy, -4.0f) && FEQ(r.gy.pos, 80.0f));
    }

    printf("== D) Yön kenarı hiç yoksa → düşüş yine en yakın aday ==\n");
    {
        Rect g{ 300, 48, 360, 72 };   // üst +2 (iç), alt +8 (DIŞ), merkez +5 (iç)
        Result rDown = Calc(g, &tg1, 1, 430, 460, 6.0f, 0, +1);  // aşağı: alt yok
        ck("aşağı sürüklerken alt kenar DIŞ → düşüş üst/merkezden en yakın (üst, dy=+2)",
           rDown.gy.active && FEQ(rDown.dy, 2.0f) && FEQ(rDown.gy.pos, 50.0f));
    }

    printf("== E) ZIPLAMA YOK — tek yönlü sürüklemede kenar SABİT ==\n");
    {
        // Δh=6 senaryosu: v8.8 (dir=0) y=48→52→56'da kazanan kenarı
        // üst→merkez→alt olarak DEĞİŞTİRİYORDU (eşitsizlik!). v8.9'da yukarı
        // sürükleme boyunca hep ÜST kazanır.
        float posV88[3] = { 0, 0, 0 }, posV89Up[3] = { 0, 0, 0 };
        float ys[3] = { 48.0f, 52.0f, 56.0f };
        for (int i = 0; i < 3; ++i) {
            Rect g{ 300, ys[i], 360, ys[i] + 24 };
            Result r0  = Calc(g, &tg1, 1, 430, 460, 6.0f, 0,  0);   // v8.8
            Result rUp = Calc(g, &tg1, 1, 430, 460, 6.0f, 0, -1);   // v8.9 yukarı
            posV88[i] = r0.gy.active ? r0.gy.pos : -1;
            posV89Up[i] = rUp.gy.active ? rUp.gy.pos : -1;
        }
        ck("v8.8 belgesi: kazanan kenar üst(50)→merkez(65)→alt(80) ZIPLIYORDU",
           FEQ(posV88[0], 50.0f) && FEQ(posV88[1], 65.0f) && FEQ(posV88[2], 80.0f));
        ck("v8.9 yukarı: üç konumda da hep ÜST kenar (50/50/50) — sabit",
           FEQ(posV89Up[0], 50.0f) && FEQ(posV89Up[1], 50.0f) && FEQ(posV89Up[2], 50.0f));
        // aşağı sürükleme: alt kenar iç olduğu her konumda ALT kazanır
        Rect g52{ 300, 52, 360, 76 }, g56{ 300, 56, 360, 80 };
        Result rD52 = Calc(g52, &tg1, 1, 430, 460, 6.0f, 0, +1);
        Result rD56 = Calc(g56, &tg1, 1, 430, 460, 6.0f, 0, +1);
        ck("v8.9 aşağı: alt kenar içindeyken hep ALT (80/80) — sabit",
           FEQ(rD52.gy.pos, 80.0f) && FEQ(rD56.gy.pos, 80.0f));
    }

    printf("== F) X ekseni aynası (sola→SOL, sağa→SAĞ) ==\n");
    {
        Rect tgX{ 100, 50, 166, 80 };            // genişlik 66 (gruptan +6)
        Rect g{ 104, 300, 164, 340 };            // sol -4, sağ +2, merkez -1
        Result rL  = Calc(g, &tgX, 1, 430, 460, 6.0f, -1, 0);   // SOLA
        Result rR  = Calc(g, &tgX, 1, 430, 460, 6.0f, +1, 0);   // SAĞA
        Result r0  = Calc(g, &tgX, 1, 430, 460, 6.0f,  0, 0);   // hareketsiz
        ck("SOLA sürükleme → SOL kenar (dx=-4, çizgi x=100)",
           rL.gx.active && FEQ(rL.dx, -4.0f) && FEQ(rL.gx.pos, 100.0f));
        ck("SAĞA sürükleme → SAĞ kenar (dx=+2, çizgi x=166)",
           rR.gx.active && FEQ(rR.dx, 2.0f) && FEQ(rR.gx.pos, 166.0f));
        ck("hareketsiz → v8.8 en yakın (merkez, dx=-1, çizgi x=133)",
           r0.gx.active && FEQ(r0.dx, -1.0f) && FEQ(r0.gx.pos, 133.0f));
    }

    printf("== G) Form kenarı da yön kuralına uyar + düşüş ==\n");
    {
        Rect g{ 360, 300, 427, 340 };            // sağ kenar formW'ye +3
        Result rR = Calc(g, nullptr, 0, 430, 460, 6.0f, +1, 0);  // sağa
        Result rL = Calc(g, nullptr, 0, 430, 460, 6.0f, -1, 0);  // sola (sol uzak)
        ck("SAĞA sürükleme → form SAĞ kenarına yapışır (dx=+3)",
           rR.gx.active && FEQ(rR.dx, 3.0f) && FEQ(rR.gx.pos, 430.0f));
        ck("form kenarı kılavuzu form boyunca uzanır (y 0..460)",
           rR.gx.active && FEQ(rR.gx.from, 0.0f) && FEQ(rR.gx.to, 460.0f));
        ck("SOLA sürükleme ama sol uzak → düşüş: yine en yakın (sağ, dx=+3)",
           rL.gx.active && FEQ(rL.dx, 3.0f) && FEQ(rL.gx.pos, 430.0f));
    }

    printf("== H) Aday yoksa yapışma yok (regresyon) ==\n");
    {
        Rect g{ 10, 10, 70, 50 };
        Result r = Calc(g, nullptr, 0, 0, 0, 6.0f, 0, -1);
        ck("hedef/form yok → kılavuz yok", !r.gx.active && !r.gy.active &&
           FEQ(r.dx, 0.0f) && FEQ(r.dy, 0.0f));
        Rect g2{ 300, 300, 360, 340 };           // her şey >6 px uzak
        Result r2 = Calc(g2, &tg1, 1, 430, 460, 6.0f, 0, -1);
        ck("tüm adaylar eşik dışı → yapışma yok", !r2.gy.active && FEQ(r2.dy, 0.0f));
    }

    printf("== I) Editör kaynağı — v8.9/v8.10 entegrasyonu ==\n");
    ck("canvas.cpp: sürükleme yönü hesaplanıyor (dirX/dirY)",
       HAS("src/canvas.cpp", "int dirX = 0, dirY = 0;"));
    ck("snap.h v8.10: ölü bölge ±1.5 (netDX/netDY < -dead)",
       HAS("src/snap.h", "netDX < -dead") && HAS("src/snap.h", "netDY < -dead"));
    ck("canvas.cpp: v8.10 snap::Dirs çağrısı (ölü bölge + birincil eksen)",
       HAS("src/canvas.cpp", "snap::Dirs("));
    ck("canvas.cpp: yön snap::Calc'e geçiyor (dirX, dirY)",
       HAS("src/canvas.cpp", "dirX, dirY);"));
    ck("canvas.cpp: v8.9 YÖN KURALI açıklaması",
       HAS("src/canvas.cpp", "Y\303\226N KURALI"));
    ck("canvas.cpp: v8.10 snap::Collect çağrısı (çoklu kılavuz)",
       HAS("src/canvas.cpp", "snap::Collect("));
    ck("snap.h: v8.9 sürüm notu",          HAS("src/snap.h", "v8.9"));
    ck("snap.h: v8.10 sürüm notu",         HAS("src/snap.h", "v8.10"));
    ck("snap.h: yön kenarı baskınlığı",    HAS("src/snap.h", "Y\303\226N KENARI BASKINDIR"));
    ck("snap.h: hedef dikdörtgeni DEĞERLE (scope-güvenli)",
       HAS("src/snap.h", "DE\304\236ERLE"));
    // v8.8 imzaları yerinde kalmalı (test_v88_logic.cpp geriye dönük uyum)
    ck("canvas.cpp: v8.8 imzası 'hizalama kazan' duruyor",
       HAS("src/canvas.cpp", "hizalama kazan"));
    ck("canvas.cpp: ALT ile geçici kapatma (VS) duruyor",
       HAS("src/canvas.cpp", "!io.KeyAlt"));
    ck("canvas.cpp: snap::Calc entegrasyonu + kılavuz çizimi duruyor",
       HAS("src/canvas.cpp", "snap::Calc(") && HAS("src/canvas.cpp", "s_snapGXs.e[k]"));

    printf("\nSONUC: %d PASS, %d FAIL\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
