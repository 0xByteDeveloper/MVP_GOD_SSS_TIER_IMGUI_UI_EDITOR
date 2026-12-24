// ============================================================================
//  test_v89_logic.cpp — v8.9 doğrulamaları (v8.11 kuralına göre güncellendi)
//   SNAPLINE YÖN KURALI — v8.9 kullanıcı talebi:
//   "bazı objeler alt kenara, bazı objeler üst kenarına göre hizalıyordu; bu
//    eşit olmalı — yukarı sürüklüyorsam yukarı kenar, aşağı sürüklüyorsam
//    aşağı kenar gibi. Bu konuda eşitsizlik ve eksiklik var, düzelt."
//
//   v8.9 ÇÖZÜMÜ (TARİHÇE): sürükleme yönü kenarı ZORLA kazandırıyordu —
//   "yön kenarı eşiği içindeyse KESİN kazanır". Bu, eşitsizliği bitirdi ama
//   v8.11'de kullanıcı yeni bir eksiklik bildirdi:
//   "üst konumdan aşağı kaydırınca ALT değil ORTA'yı ayarlatsın; yine aşağı
//    indirirsem ALT kenarı ayarlatsın; aşağıdan yukarı da AYNI ŞEKİLDE."
//   Yani yön-kenarı diktatörlüğü ORTA durağı ATIYORDU (tek yönlü sürüklemede
//   kazanan kenar ASLA değişmediği için ara duraklara uğranmıyordu).
//
//   v8.11 ÇÖZÜMÜ (BU TESTİN BEKLEDİĞİ KURAL):
//   * TÜM adaylar (üst/merkez/alt, sol/merkez/sağ, form dahil) tek havuzda;
//     EN YAKIN kazanır (v8.8 özü — deterministik, titreşim yok).
//   * YÖN yalnız BERABERLİKLERİ (±0.01) çözer: sürükleme yönüne ÇEKEN aday
//     geri çekeni ezer. v8.9'un "eşitlik" talebi burada yaşar:
//     aynı konum, ters yön → ters durak (A/B bölümleri).
//   * Düşüş korunur: yön kenarı eşik dışıysa en yakın aday (C/D bölümleri —
//     x2 senaryosu: sağa sürüklerken sol kenar hizalanabilir).
//
//   A) BERABERLİKTE YÖN: üst↔orta ve orta↔alt beraberlik noktalarında yön
//      durak seçer (yukarı → üst/orta, aşağı → orta/alt)
//   B) EŞİTLİK: aynı konum + TERS yön → TERS durak (v8.9 talebi sürer)
//   C) Düşüş: yön kenarı eşik DIŞI → en yakın aday (v8.8/x2 korunur)
//   D) Yön kenarı hiç yoksa → yine en yakın aday
//   E) SIRALI İLERLEME + TİTREME YOK: aşağı süpürmede üst→orta→alt SIRASI;
//      sabit konumda sonuç deterministik
//   F) X ekseni aynası (beraberlikte sola→SOL, sağa→SAĞ/merkez)
//   G) Form kenarı hedefi + düşüş
//   H) Aday yoksa yapışma yok (regresyon guard)
//   I) Editör kaynağı entegrasyonu (canvas.cpp + snap.h; v8.11 işaretleri)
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

    // Sahne: hedef 100..200 × 50..80 (100×30; merkez y=65)
    Rect tg1{ 100, 50, 200, 80 };
    // Grup: 60×24 — duraklar (grup üstü için): ÜST 50 / ORTA 53 / ALT 56

    printf("== A) BERABERLİKTE YÖN — durakları yön seçer ==\n");
    {
        // üst↔orta beraberliği: ham 51.5 — üst(-1.5) ile orta(+1.5) eşit
        Rect g{ 300, 51.5f, 360, 75.5f };
        Result rUp   = Calc(g, &tg1, 1, 430, 460, 6.0f, 0, -1);   // YUKARI
        Result rDown = Calc(g, &tg1, 1, 430, 460, 6.0f, 0, +1);   // AŞAĞI
        Result rStill= Calc(g, &tg1, 1, 430, 460, 6.0f, 0,  0);   // hareketsiz
        ck("YUKARI sürükleme → ÜST kenara çeker (dy=-1.5, çizgi y=50)",
           rUp.gy.active && FEQ(rUp.dy, -1.5f) && FEQ(rUp.gy.pos, 50.0f));
        ck("AŞAĞI sürükleme → ORTAYA çeker (dy=+1.5, çizgi y=65)",
           rDown.gy.active && FEQ(rDown.dy, 1.5f) && FEQ(rDown.gy.pos, 65.0f));
        ck("hareketsiz eksen → KindPrio: merkez (dy=+1.5, çizgi y=65)",
           rStill.gy.active && FEQ(rStill.dy, 1.5f) && FEQ(rStill.gy.pos, 65.0f));
        // orta↔alt beraberliği: ham 54.5 — orta(-1.5) ile alt(+1.5) eşit
        Rect g2{ 300, 54.5f, 360, 78.5f };
        Result rD2 = Calc(g2, &tg1, 1, 430, 460, 6.0f, 0, +1);    // AŞAĞI
        Result rU2 = Calc(g2, &tg1, 1, 430, 460, 6.0f, 0, -1);    // YUKARI
        ck("AŞAĞI sürükleme → ALT kenara çeker (dy=+1.5, çizgi y=80)",
           rD2.gy.active && FEQ(rD2.dy, 1.5f) && FEQ(rD2.gy.pos, 80.0f));
        ck("YUKARI sürükleme → ORTAYA çeker (dy=-1.5, çizgi y=65)",
           rU2.gy.active && FEQ(rU2.dy, -1.5f) && FEQ(rU2.gy.pos, 65.0f));
    }

    printf("== B) EŞİTLİK: aynı konum, ters yön → ters durak ==\n");
    {
        Rect g{ 300, 51.5f, 360, 75.5f };
        Result rU = Calc(g, &tg1, 1, 430, 460, 6.0f, 0, -1);
        Result rD = Calc(g, &tg1, 1, 430, 460, 6.0f, 0, +1);
        ck("yukarı(üst 50) ≠ aşağı(orta 65) — v8.9'un eşitlik talebi "
           "beraberlikte yaşıyor (v8.11)", FEQ(rU.gy.pos, 50.0f) && FEQ(rD.gy.pos, 65.0f));
        ck("sonuçlar YÖN İZLİYOR (posUp != posDown)", !FEQ(rU.gy.pos, rD.gy.pos));
    }

    printf("== C) Düşüş: yön kenarı eşik DIŞI → en yakın aday (x2 korunur) ==\n");
    {
        Rect g{ 300, 60, 360, 84 };   // üst -10 (DIŞ), alt -4 (iç), merkez -7 (DIŞ)
        Result r = Calc(g, &tg1, 1, 430, 460, 6.0f, 0, -1);   // yukarı sürüklüyoruz
        ck("üst kenar uzak → tek yakın çizgi ALT kenara yapışır (dy=-4)",
           r.gy.active && FEQ(r.dy, -4.0f) && FEQ(r.gy.pos, 80.0f));
    }

    printf("== D) Yön kenarı hiç yoksa → yine en yakın aday ==\n");
    {
        Rect g{ 300, 48, 360, 72 };   // üst +2 (iç), alt +8 (DIŞ), merkez +5 (iç)
        Result rDown = Calc(g, &tg1, 1, 430, 460, 6.0f, 0, +1);  // aşağı: alt yok
        ck("aşağı sürüklerken alt kenar DIŞ → en yakın (üst, dy=+2)",
           rDown.gy.active && FEQ(rDown.dy, 2.0f) && FEQ(rDown.gy.pos, 50.0f));
    }

    printf("== E) SIRALI İLERLEME + TİTREME YOK ==\n");
    {
        // Δh=6 senaryosu (duraklar 50/53/56): v8.8'in saf "en yakın"ı üst→orta→alt
        // SIRASI veriyordu; v8.9 bunu tek kenara SABİTLİYORDU (ara duraklar
        // atlanıyordu); v8.11 sırayı GERİ getirdi + beraberlikleri YÖN çözdü.
        // Aşağı süpürme (dirY=+1): 48→50, 52→53, 56→56 (sıralı, atlama yok)
        float posDown[3] = { 0, 0, 0 }, posUp[3] = { 0, 0, 0 };
        float ys[3] = { 48.0f, 52.0f, 56.0f };
        for (int i = 0; i < 3; ++i) {
            Rect g{ 300, ys[i], 360, ys[i] + 24 };
            Result rD = Calc(g, &tg1, 1, 430, 460, 6.0f, 0, +1);
            Result rU = Calc(g, &tg1, 1, 430, 460, 6.0f, 0, -1);
            posDown[i] = rD.gy.active ? rD.gy.pos : -1;
            posUp[i]   = rU.gy.active ? rU.gy.pos : -1;
        }
        ck("aşağı süpürme: üst(50)→orta(65)→alt(80) SIRALI duraklar",
           FEQ(posDown[0], 50.0f) && FEQ(posDown[1], 65.0f) && FEQ(posDown[2], 80.0f));
        ck("yukarı süpürme de SIRALI (50/65/80)",
           FEQ(posUp[0], 50.0f) && FEQ(posUp[1], 65.0f) && FEQ(posUp[2], 80.0f));
        // TİTREME YOK: aynı girdi 10 kez → hep aynı kazanan
        Rect g52{ 300, 52, 360, 76 };
        Result first = Calc(g52, &tg1, 1, 430, 460, 6.0f, 0, +1);
        bool stable = true;
        for (int i = 0; i < 10; ++i) {
            Result r = Calc(g52, &tg1, 1, 430, 460, 6.0f, 0, +1);
            if (!FEQ(r.dy, first.dy) || !FEQ(r.gy.pos, first.gy.pos)) stable = false;
        }
        ck("sabit konum 10 çağrı → aynı sonuç (beraberlik kuralı kesin)", stable);
    }

    printf("== F) X ekseni aynası (beraberlikte sola→SOL, sağa→SAĞ) ==\n");
    {
        Rect tgX{ 100, 50, 166, 80 };                 // genişlik 66 (gruptan +6)
        // sol↔merkez beraberliği: ham x=101.5 (sol -1.5, merkez +1.5)
        Rect g{ 101.5f, 300, 161.5f, 340 };
        Result rL  = Calc(g, &tgX, 1, 430, 460, 6.0f, -1, 0);   // SOLA
        Result rR  = Calc(g, &tgX, 1, 430, 460, 6.0f, +1, 0);   // SAĞA
        Result r0  = Calc(g, &tgX, 1, 430, 460, 6.0f,  0, 0);   // hareketsiz
        ck("SOLA sürükleme → SOL kenar (dx=-1.5, çizgi x=100)",
           rL.gx.active && FEQ(rL.dx, -1.5f) && FEQ(rL.gx.pos, 100.0f));
        ck("SAĞA sürükleme → merkez (dx=+1.5, çizgi x=133)",
           rR.gx.active && FEQ(rR.dx, 1.5f) && FEQ(rR.gx.pos, 133.0f));
        ck("hareketsiz → KindPrio merkez (dx=+1.5)",
           r0.gx.active && FEQ(r0.dx, 1.5f) && FEQ(r0.gx.pos, 133.0f));
        // merkez↔sağ beraberliği: ham x=104.5 (merkez -1.5, sağ +1.5)
        Rect g2{ 104.5f, 300, 164.5f, 340 };
        Result rR2 = Calc(g2, &tgX, 1, 430, 460, 6.0f, +1, 0);   // SAĞA
        Result rL2 = Calc(g2, &tgX, 1, 430, 460, 6.0f, -1, 0);   // SOLA
        ck("SAĞA sürükleme → SAĞ kenar (dx=+1.5, çizgi x=166)",
           rR2.gx.active && FEQ(rR2.dx, 1.5f) && FEQ(rR2.gx.pos, 166.0f));
        ck("SOLA sürükleme → merkez (dx=-1.5, çizgi x=133)",
           rL2.gx.active && FEQ(rL2.dx, -1.5f) && FEQ(rL2.gx.pos, 133.0f));
    }

    printf("== G) Form kenarı hedefi + düşüş ==\n");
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

    printf("== I) Editör kaynağı — v8.9/v8.10/v8.11 entegrasyonu ==\n");
    ck("canvas.cpp: sürükleme yönü hesaplanıyor (dirX/dirY)",
       HAS("src/canvas.cpp", "int dirX = 0, dirY = 0;"));
    ck("snap.h v8.10: ölü bölge ±1.5 (netDX/netDY < -dead)",
       HAS("src/snap.h", "netDX < -dead") && HAS("src/snap.h", "netDY < -dead"));
    ck("canvas.cpp: v8.10 snap::Dirs çağrısı (ölü bölge + birincil eksen)",
       HAS("src/canvas.cpp", "snap::Dirs("));
    ck("canvas.cpp: yön snap::Calc'e geçiyor (dirX, dirY)",
       HAS("src/canvas.cpp", "dirX, dirY);"));
    ck("canvas.cpp: YÖN KURALI açıklaması (v8.11'e güncellendi)",
       HAS("src/canvas.cpp", "Y\303\226N KURALI") && HAS("src/canvas.cpp", "v8.11"));
    ck("canvas.cpp: v8.10 snap::Collect çağrısı (çoklu kılavuz)",
       HAS("src/canvas.cpp", "snap::Collect("));
    ck("snap.h: v8.9 sürüm notu (tarihçe)",          HAS("src/snap.h", "v8.9"));
    ck("snap.h: v8.10 sürüm notu",                    HAS("src/snap.h", "v8.10"));
    ck("snap.h: v8.11 SIRALI İLERLEME notu",          HAS("src/snap.h", "v8.11"));
    ck("snap.h: yön yalnız BERABERLİKTE (PullsWithDir)",
       HAS("src/snap.h", "PullsWithDir"));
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
