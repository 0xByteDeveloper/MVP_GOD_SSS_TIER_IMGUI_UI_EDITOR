// ============================================================================
//  test_v811_logic.cpp — v8.11 doğrulamaları
//   SIRALI İLERLEME + ORTA ARA DURAK — kullanıcı (birebir senaryo):
//   "Button1 boyutu 120x24, konum 240,320. Button2 boyutu 120x32, konum
//    369,320. Button1'i sürükledim, button2'nin ÜST konumunu algılayıp üst
//    kenara eşitledi. Biraz aşağı kaydırmak istediğimde ALT konuma eşitliyor
//    fakat eksiklik var: üst konumdan aşağı kaydırınca ALT değil ORTA'yı
//    ayarlatsın; yine aşağı indirirsem ALT kenarı ayarlatsın. Aşağıdan
//    yukarı da aynı şekilde. Yani ORTA olayını öğrensin."
//
//   Duraklar (button1'in üst kenarı için): ÜST 320 / ORTA 324 / ALT 328.
//
//   A) Kullanıcının senaryosu — 4 adım: üst→orta, orta→alt, alt→orta, orta→üst
//   B) BERABERLİKTE YÖN: aynı ham konumdan (326 / 322) ters yön → ters durak
//   C) SIRALI İLERLEME: ham 319→329 tarama — üst→orta→alt SIRASI, atlama YOK
//      + ters tarama alt→orta→üst
//   D) TUTUNMA: üst hizada +1 px kaydırınca ORTA'ya DEĞİL, üstte TUTUNUR
//      (en yakın kazanır; beraberlik yoksa yön karışmaz)
//   E) TİTREME YOK: sabit konumda Calc tekrar tekrar aynı sonucu verir
//   F) x2 REGRESYON: sağa sürüklerken SOL kenar hizası yine kazanır
//      (v8.8 düşüşü + yönün "çeken" kuralı sağ edge'i değil solu tutar)
//   G) EŞ BOYUT BERABERLİĞİ: üç aday da eşitse merkez kazanır (KindPrio)
//   H) FORM hedefi + düşüş korunur
//   I) Editör kaynağı entegrasyonu (snap.h v8.11 + canvas.cpp + model odak)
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

    // KULLANICININ SENARYOSU — birebir:
    //   button1: 120x24 @ (240,320) → 240..360 × 320..344 (merkez y 332)
    //   button2: 120x32 @ (369,320) → 369..489 × 320..352 (merkez y 336)
    //   duraklar (button1 üstü): ÜST 320 / ORTA 324 / ALT 328
    Rect btn2{ 369.0f, 320.0f, 489.0f, 352.0f };
    const float FW = 800.0f, FH = 600.0f;    // geniş form — kenarlar müdahale etmesin
    auto Grp = [](float top) { return Rect{ 240.0f, top, 360.0f, top + 24.0f }; };
    auto CalcY = [&](float top, int dirY) {
        Rect g = Grp(top);
        return Calc(g, &btn2, 1, FW, FH, 6.0f, 0, dirY);
    };

    printf("== A) Kullanıcının senaryosu — üst→orta→alt→orta→üst ==\n");
    {
        // 1) ÜST hizadan (320) +2 px aşağı sürükle: ham 322 — üst(-2) ile
        //    orta(+2) BERABER; aşağı yön ORTA'YI çeker → ORTA (kullanıcı:
        //    "üst konumdan aşağı kaydırınca ALT değil ORTA'yı ayarlatsın")
        Result r = CalcY(322.0f, +1);
        ck("üst hizadan biraz aşağı → ORTA durak: dy=+2 (y=324)",
           r.gy.active && FEQ(r.dy, 2.0f) && FEQ(r.gy.pos, 336.0f));
        // 2) ORTA hizadan (324) +2 px aşağı: ham 326 — orta(-2) ile alt(+2)
        //    beraber; aşağı yön ALT'ı çeker → ALT ("yine aşağı indirirsem")
        r = CalcY(326.0f, +1);
        ck("orta hizadan yine aşağı → ALT durak: dy=+2 (y=328)",
           r.gy.active && FEQ(r.dy, 2.0f) && FEQ(r.gy.pos, 352.0f));
        // 3) ALT hizadan (328) -2 px yukarı: ham 326 — alt(+2) ile orta(-2)
        //    beraber; yukarı yön ORTA'YI çeker → ORTA
        r = CalcY(326.0f, -1);
        ck("alt hizadan yukarı → ORTA durak: dy=-2 (y=324)",
           r.gy.active && FEQ(r.dy, -2.0f) && FEQ(r.gy.pos, 336.0f));
        // 4) ORTA hizadan (324) -2 px yukarı: ham 322 — orta(+2) ile üst(-2)
        //    beraber; yukarı yön ÜSTÜ çeker → ÜST
        r = CalcY(322.0f, -1);
        ck("orta hizadan yukarı → ÜST durak: dy=-2 (y=320)",
           r.gy.active && FEQ(r.dy, -2.0f) && FEQ(r.gy.pos, 320.0f));
    }

    printf("== B) BERABERLİKTE YÖN — aynı konum, ters yön → ters durak ==\n");
    {
        Result down = CalcY(326.0f, +1), up = CalcY(326.0f, -1);
        ck("ham 326: AŞAĞI → alt kenar (352), YUKARI → merkez (336)",
           FEQ(down.gy.pos, 352.0f) && FEQ(up.gy.pos, 336.0f));
        down = CalcY(322.0f, +1); up = CalcY(322.0f, -1);
        ck("ham 322: AŞAĞI → merkez (336), YUKARI → üst kenar (320)",
           FEQ(down.gy.pos, 336.0f) && FEQ(up.gy.pos, 320.0f));
    }

    printf("== C) SIRALI İLERLEME — duraklar SIRAYLA, atlama YOK ==\n");
    {
        // aşağı tarama: 319→329 → 320x3, 324x4, 328x4 (beraberlik sınırında
        // YÖNÜN ÇEKTİĞİ durak kazanır: 322'de üst↔orta beraberliği → ORTA,
        // 326'da orta↔alt beraberliği → ALT — duraklar tam eşit uzaklıkta devreye girer)
        float wantDown[11] = { 320,320,320,324,324,324,324,328,328,328,328 };
        bool okDown = true;
        for (int i = 0; i <= 10; ++i) {
            Result r = CalcY(319.0f + (float)i, +1);
            float got = r.gy.active ? (319.0f + (float)i + r.dy) : -1.0f;
            if (!FEQ(got, wantDown[i])) { okDown = false;
                printf("    i=%d ham=%.0f got=%.1f want=%.0f\n", i, 319.0f + i, got, wantDown[i]); }
        }
        ck("aşağı tarama 319→329: 320→324→328 SIRALI (320x3, 324x4, 328x4)", okDown);
        // yukarı tarama: 330→318 → 328x4, 324x4, 320x5 (beraberlik sınırları:
        // 326'da alt→orta, 322'de orta→üst geçişidir; 327 hâlâ altına tutunur)
        float wantUp[13] = { 328,328,328,328,324,324,324,324,320,320,320,320,320 };
        bool okUp = true;
        for (int i = 0; i <= 12; ++i) {
            Result r = CalcY(330.0f - (float)i, -1);
            float got = r.gy.active ? (330.0f - (float)i + r.dy) : -1.0f;
            if (!FEQ(got, wantUp[i])) { okUp = false;
                printf("    i=%d ham=%.0f got=%.1f want=%.0f\n", i, 330.0f - i, got, wantUp[i]); }
        }
        ck("yukarı tarama 330→318: 328→324→320 SIRALI", okUp);
    }

    printf("== D) TUTUNMA — beraberlik yoksa en yakın durak TUTUNUR ==\n");
    {
        // üst hizada (320) +1 px: üst aday 1 px, orta 3 px → üst KALIR
        // (v8.9 diktatörlüğü gibi İLERİ ATMAnın tam tersi: geri de atlamaz)
        Result r = CalcY(321.0f, +1);
        ck("üst hizada +1 px → hâlâ ÜST (dy=-1): ORTA'ya ZIPLAMAZ",
           r.gy.active && FEQ(r.dy, -1.0f) && FEQ(r.gy.pos, 320.0f));
        r = CalcY(325.0f, +1);
        ck("orta hizada +1 px → hâlâ ORTA (dy=-1): ALT'a ZIPLAMAZ",
           r.gy.active && FEQ(r.dy, -1.0f) && FEQ(r.gy.pos, 336.0f));
        r = CalcY(327.0f, -1);
        ck("alt hizada -1 px → hâlâ ALT (dy=+1): ORTA'ya ZIPLAMAZ",
           r.gy.active && FEQ(r.dy, 1.0f) && FEQ(r.gy.pos, 352.0f));
    }

    printf("== E) TİTREME YOK — deterministik ==\n");
    {
        bool same = true;
        Result first = CalcY(322.0f, +1);
        for (int i = 0; i < 20; ++i) {
            Result r = CalcY(322.0f, +1);
            if (!FEQ(r.dy, first.dy) || !FEQ(r.gy.pos, first.gy.pos)) same = false;
        }
        ck("aynı girdi 20 çağrı → hep aynı sonuç (beraberlik kuralı kesin)", same);
    }

    printf("== F) x2 REGRESYON — sağa sürüklerken SOL kenar ==\n");
    {
        // v8.8 senaryosu: button1 90x28 @ (40,40), button2 120x34 @ (240,60);
        // +197,+20 sürükle → ham x=237: sol +3 (tek yakın aday) → x=240
        Rect t2{ 240, 60, 360, 94 };
        Rect g{ 237, 60, 327, 88 };
        Result r = Calc(g, &t2, 1, 430, 460, 6.0f, +1, +1);
        ck("sağa sürükleme → SOL kenar hizası (dx=+3, çizgi x=240)",
           r.gx.active && FEQ(r.dx, 3.0f) && FEQ(r.gx.pos, 240.0f));
    }

    printf("== G) EŞ BOYUT BERABERLİĞİ — üç aday eşit → merkez (KindPrio) ==\n");
    {
        Rect tg{ 100, 60, 220, 94 };          // 120x34
        Rect g{ 300, 62, 420, 96 };           // 120x34 — üst/merkez/alt hepsi -2
        Result r = Calc(g, &tg, 1, 430, 460, 6.0f, 0, 0);
        ck("eş boyutta beraberlik → merkez önceliği (dy=-2)",
           r.gy.active && FEQ(r.dy, -2.0f));
    }

    printf("== H) FORM hedefi + düşüş ==\n");
    {
        Rect g{ 360, 300, 427, 340 };          // sağ kenar formW'ye +3
        Result rR = Calc(g, nullptr, 0, 430, 460, 6.0f, +1, 0);
        Result rL = Calc(g, nullptr, 0, 430, 460, 6.0f, -1, 0);
        ck("SAĞA sürükleme → form sağ kenarı (dx=+3)",
           rR.gx.active && FEQ(rR.dx, 3.0f) && FEQ(rR.gx.pos, 430.0f));
        ck("SOLA sürükleme ama sol uzak → düşüş: yine en yakın (dx=+3)",
           rL.gx.active && FEQ(rL.dx, 3.0f) && FEQ(rL.gx.pos, 430.0f));
        Rect far{ 300, 300, 360, 340 };
        Result r2 = Calc(far, nullptr, 0, 0, 0, 6.0f, 0, -1);
        ck("hedef/form yok → kılavuz yok", !r2.gx.active && !r2.gy.active &&
           FEQ(r2.dx, 0.0f) && FEQ(r2.dy, 0.0f));
    }

    printf("== I) Editör kaynağı — v8.11 entegrasyonu ==\n");
    ck("snap.h: v8.11 sürüm notu (SIRALI İLERLEME)",
       HAS("src/snap.h", "v8.11") && HAS("src/snap.h", "SIRALI"));
    ck("snap.h: ORTA ara durak açıklaması (320/324/328)",
       HAS("src/snap.h", "320") && HAS("src/snap.h", "324"));
    ck("snap.h: yön yalnız BERABERLİKTE bağlar",
       HAS("src/snap.h", "BERABERL") && HAS("src/snap.h", "PullsWithDir"));
    ck("canvas.cpp: v8.11 YÖN KURALI açıklaması güncellendi",
       HAS("src/canvas.cpp", "v8.11") && HAS("src/canvas.cpp", "Y\303\226N KURALI"));
    ck("canvas.cpp: snap::Dirs hâlâ hesaplanıyor (ölü bölge + birincil eksen)",
       HAS("src/canvas.cpp", "snap::Dirs(d.x, d.y, &dirX, &dirY);"));
    ck("canvas.cpp: yön snap::Calc'e geçiyor (dirX, dirY)",
       HAS("src/canvas.cpp", "dirX, dirY);"));
    ck("model.cpp: v8.11 odak — FocusChangedBetween var",
       HAS("src/model.cpp", "FocusChangedBetween"));
    ck("model.cpp: seçim isimle taşınıyor (SelectionNames)",
       HAS("src/model.cpp", "SelectionNames") && HAS("src/model.cpp", "RestoreSelectionNames"));
    ck("ui_editor.cpp: selfocus test kancası (Ctrl+Z/Y odak kanıtı)",
       HAS("src/ui_editor.cpp", "selfocus") && HAS("src/ui_editor.cpp", "FOCUS:FORM"));
    ck("model.h: v8.11 odak bildirimleri",
       HAS("src/model.h", "FocusChangedBetween") && HAS("src/model.h", "SelectionNames"));

    printf("\nSONUC: %d PASS, %d FAIL\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
