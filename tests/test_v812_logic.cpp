// ============================================================================
//  test_v812_logic.cpp — v8.12 doğrulamaları
//   SNAPLINE > GRID — kullanıcı (birebir senaryo):
//   "Güzel full çalışıyor, fakat boyutlar buton1 120x32, buton2 104x24 olunca
//    ORTALAMA olmuyor — sadece üst ve alt kenar oluyor; ama ORTADA da
//    olabilmeli."
//
//   KÖK NEDEN: canvas akışı ızgara (GRID_SIZE=8) yuvarlamasını snap hesabından
//   ÖNCE uyguluyordu. 32/24 yükseklik farkında dikey duraklar ÜST 320 /
//   ORTA 324 / ALT 328 — ORTA 8'in katı OLMADIĞINDAN ham fare oraya asla
//   ulaşamıyor; üst(320)/alt(328) d=0 ile hep kazanıyordu. v8.11 E2E testleri
//   "snap off" ile yapıldığından (grid yuvarlaması kapalı) eksik testte
//   görünmüyordu. GERÇEK kullanımda grid AÇIK.
//
//   ÇÖZÜM (canvas.cpp v8.12): 1) HAM konum uygula; 2) snap adaylarını HAM
//   konumdan hesapla; 3) aday VARSA düzeltmeyi uygula ve grid'i EZ (VS:
//   snapline > snap-to-grid), aday YOKSA klasik grid yuvarlaması.
//
//   A) Kullanıcı senaryosu — sürüklenen 104x24, hedef 120x32: 320/324/328
//   B) TERS yön — sürüklenen 120x32, hedef 104x24: 320/316/312 (yukarı sıra)
//   C) ESKİ (v8.11) akış simülasyonu — grid açıkken ORTA KAÇIYOR (kanıt)
//      YENİ (v8.12) akış — grid açıkken ORTA YAKALANIYOR
//   D) Grid açıkken SIRALI durak taraması (orig 320, delta 0..10 → 320,324,328)
//      + yukarı tarama (delta 0..-10 → 320,316,312)
//   E) Snap YOKSA grid davranışı birebir korunur (uzakta sürükleme → 8'lik)
//      + grid KAPALIYKEN ham akış (v8.11 "snap off" testleriyle uyum)
//   F) YATAY merkez durak da çalışır (genişlik farkı 120 ↔ 104)
//   G) TİTREME YOK — aynı girdi hep aynı sonuç
//   H) Editör kaynağı entegrasyonu (canvas.cpp v8.12 akış işaretleri)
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

// ---------------------------------------------------------------------------
// canvas.cpp akış simülasyonları (Y kanalı — birebir):
//   v8.11 ESKİ: grid ÖNCE → snap grid'li konumdan → düzeltme
//   v8.12 YENİ: ham konum → snap HAM'dan → aday VARSA grid'i EZ, yoksa grid
// ---------------------------------------------------------------------------
static const float FW = 800.0f, FH = 600.0f;   // geniş form — kenarlar müdahale etmesin

static int GridRound(int v) { return (v + 4) / 8 * 8; }   // GRID_SIZE=8

static int FlowY_v811_old(int origY, int deltaY, bool gridOn,
                          const snap::Rect& target, int grpH) {
    int ny = origY + deltaY;
    if (gridOn) ny = GridRound(ny);                        // 1) grid ÖNCE
    snap::Rect g{ 240.0f, (float)ny, 344.0f, (float)ny + grpH };
    int dirY = deltaY > 0 ? +1 : (deltaY < 0 ? -1 : 0);
    snap::Result r = snap::Calc(g, &target, 1, FW, FH, 6.0f, 0, dirY);
    int iy = (int)(r.dy < 0 ? r.dy - 0.5f : r.dy + 0.5f);
    return ny + iy;                                        // 2) düzeltme grid'li konumdan
}

static int FlowY_v812_new(int origY, int deltaY, bool gridOn,
                          const snap::Rect& target, int grpH) {
    float ham = (float)(origY + deltaY);                   // 1) HAM konum
    snap::Rect g{ 240.0f, ham, 344.0f, ham + (float)grpH };
    int dirY = deltaY > 0 ? +1 : (deltaY < 0 ? -1 : 0);
    snap::Result r = snap::Calc(g, &target, 1, FW, FH, 6.0f, 0, dirY);
    bool snapY = r.gy.active;                               // 2) aday VAR MI
    int iy = (int)(r.dy < 0 ? r.dy - 0.5f : r.dy + 0.5f);
    if (snapY) return (int)ham + iy;                       // 3) aday varsa grid'i EZ
    if (gridOn) return GridRound((int)ham);                //    yoksa grid yuvarla
    return (int)ham;
}

int main() {
    using namespace snap;

    printf("== A) Kullanıcı senaryosu — sürüklenen 104x24, hedef 120x32 ==\n");
    {
        // button1: 120x32 @ (369,320) → 369..489 × 320..352 (merkez y 336)
        // button2: 104x24 @ (240,320) → sürüklenen (merkez y üst+12)
        // duraklar (sürüklenenin üst kenarı): ÜST 320 / ORTA 324 / ALT 328
        Rect btn1{ 369.0f, 320.0f, 489.0f, 352.0f };
        auto CalcY = [&](float top, int dirY) {
            Rect g{ 240.0f, top, 344.0f, top + 24.0f };
            return Calc(g, &btn1, 1, FW, FH, 6.0f, 0, dirY);
        };
        Result r = CalcY(322.0f, +1);        // üst(-2) ↔ merkez(+2) beraberlik
        ck("üstten +2 aşağı (ham 322) → ORTA: dy=+2, merkez hattı y=336",
           r.gy.active && FEQ(r.dy, 2.0f) && FEQ(r.gy.pos, 336.0f));
        r = CalcY(324.0f, +1);
        ck("ham 324 → ORTA tam oturur: dy=0 (merkez hattı)",
           r.gy.active && FEQ(r.dy, 0.0f) && FEQ(r.gy.pos, 336.0f));
        r = CalcY(326.0f, +1);               // orta(-2) ↔ alt(+2) beraberlik
        ck("ortadan +2 aşağı (ham 326) → ALT: dy=+2, alt kenar y=352",
           r.gy.active && FEQ(r.dy, 2.0f) && FEQ(r.gy.pos, 352.0f));
        r = CalcY(328.0f, +1);
        ck("ham 328 → ALT tam oturur: dy=0",
           r.gy.active && FEQ(r.dy, 0.0f) && FEQ(r.gy.pos, 352.0f));
    }

    printf("== B) TERS yön — sürüklenen 120x32, hedef 104x24 (yukarı sıra) ==\n");
    {
        // hedef: 104x24 @ (369,320) → 320..344 (merkez y 332)
        // sürüklenen: 120x32 (merkez y üst+16)
        // duraklar: ÜST 320 / ORTA 316 / ALT 312
        Rect btnS{ 369.0f, 320.0f, 473.0f, 344.0f };
        auto CalcY = [&](float top, int dirY) {
            Rect g{ 240.0f, top, 360.0f, top + 32.0f };
            return Calc(g, &btnS, 1, FW, FH, 6.0f, 0, dirY);
        };
        Result r = CalcY(318.0f, -1);        // üst(+2) ↔ merkez(-2) beraberlik
        ck("üstten -2 yukarı (ham 318) → ORTA: dy=-2 (y=316)",
           r.gy.active && FEQ(r.dy, -2.0f) && FEQ(r.gy.pos, 332.0f));
        r = CalcY(316.0f, -1);
        ck("ham 316 → ORTA tam oturur: dy=0",
           r.gy.active && FEQ(r.dy, 0.0f) && FEQ(r.gy.pos, 332.0f));
        r = CalcY(314.0f, -1);               // merkez(+2) ↔ alt(-2) beraberlik
        ck("ortadan -2 yukarı (ham 314) → ALT: dy=-2 (y=312)",
           r.gy.active && FEQ(r.dy, -2.0f) && FEQ(r.gy.pos, 344.0f));
    }

    printf("== C) ESKİ akış ORTA'yı kaçırıyor — YENİ akış yakalıyor (kanıt) ==\n");
    {
        Rect btn1{ 369.0f, 320.0f, 489.0f, 352.0f };   // hedef 120x32
        // ESKİ (v8.11) akış: grid AÇIK, orig 320, fare +2 aşağı
        int oldRes = FlowY_v811_old(320, +2, true, btn1, 24);
        ck("v8.11 akışı (grid açık): ham 322 → grid 320 → ÜST kalır (320) — ORTA KAÇIYOR",
           oldRes == 320);
        // YENİ (v8.12) akış: aynı girdi
        int newRes = FlowY_v812_new(320, +2, true, btn1, 24);
        ck("v8.12 akışı (grid açık): ham 322 → ORTA yakalanır (324) — grid EZİLDİ",
           newRes == 324);
        // fare +6 (ham 326): orta↔alt beraberliği, aşağı → ALT
        ck("v8.12 (grid açık): ham 326 → ALT yakalanır (328)",
           FlowY_v812_new(320, +6, true, btn1, 24) == 328);
        // fare +4 (ham 324): merkez tam d=0
        ck("v8.12 (grid açık): ham 324 → ORTA d=0 (324)",
           FlowY_v812_new(320, +4, true, btn1, 24) == 324);
        // fare +3 (ham 323): merkez 1 px yakın → ORTA
        ck("v8.12 (grid açık): ham 323 → ORTA (324) — grid'e uymayan durak",
           FlowY_v812_new(320, +3, true, btn1, 24) == 324);
    }

    printf("== D) Grid açıkken SIRALI durak taraması (atlama YOK) ==\n");
    {
        Rect btn1{ 369.0f, 320.0f, 489.0f, 352.0f };
        // aşağı: ham = 320+delta → ham 320/321 üst TUTUNUR, 322..325 ORTA, 326+ ALT
        // (ham 322: üst(-2)↔ORTA(+2) beraberliği, aşağı → ORTA — kullanıcının talebi)
        int wantDown[11] = { 320,320,324,324,324,324,328,328,328,328,328 };
        bool okDown = true;
        for (int i = 0; i <= 10; ++i) {
            int got = FlowY_v812_new(320, i, true, btn1, 24);
            if (got != wantDown[i]) { okDown = false;
                printf("    delta=%d got=%d want=%d\n", i, got, wantDown[i]); }
        }
        ck("aşağı tarama (grid açık): 320→324→328 SIRALI, ORTA dahil", okDown);
        // yukarı (sürüklenen 120x32, hedef 104x24): ham = 320-delta
        // → ham 320/319 üst, 318..315 ORTA, 314.. ALT (320/316/312 SIRASI)
        Rect btnS{ 369.0f, 320.0f, 473.0f, 344.0f };
        int wantUp[11] = { 320,320,316,316,316,316,312,312,312,312,312 };
        bool okUp = true;
        for (int i = 0; i <= 10; ++i) {
            int got = FlowY_v812_new(320, -i, true, btnS, 32);
            if (got != wantUp[i]) { okUp = false;
                printf("    delta=-%d got=%d want=%d\n", i, got, wantUp[i]); }
        }
        ck("yukarı tarama (grid açık): 320→316→312 SIRALI, ORTA dahil", okUp);
    }

    printf("== E) Snap YOKSA grid korunur; grid KAPALIYKEN ham akış ==\n");
    {
        // hedeften UZAKTA sürükleme (y=100 hedefi, buton y=500'den 520'ye):
        // hiçbir snap adayı → grid yuvarlaması ESKİSİ gibi çalışır
        Rect far{ 369.0f, 100.0f, 489.0f, 132.0f };
        int oldRes = FlowY_v811_old(500, +20, true, far, 24);
        int newRes = FlowY_v812_new(500, +20, true, far, 24);
        ck("snap yok + grid açık: v8.12 sonuç v8.11 ile BİREBİR (520, 8'lik adım)",
           oldRes == 520 && newRes == 520);
        // grid KAPALI + snap YOK: ham konum korunur
        ck("snap yok + grid KAPALI: ham konum (520) korunur",
           FlowY_v812_new(500, +20, false, far, 24) == 520);
        // grid KAPALI + snap VAR: v8.11 'snap off' testleriyle aynı sonuç
        // (v811 E2E 1: ham 322, grid yok → ORTA 324 — v8.12 birebir verir)
        Rect btn1{ 369.0f, 320.0f, 489.0f, 352.0f };
        ck("grid kapalı + snap: ham 322 → ORTA 324 (v8.11 E2E ile uyumlu)",
           FlowY_v812_new(320, +2, false, btn1, 24) == 324);
        // TAM hizada (320) snap var d=0: grid'e rağmen hizada kalır
        ck("grid açık + üst hizada d=0: 320 kalır (grid onu KAYDIRMAZ)",
           FlowY_v812_new(320, 0, true, btn1, 24) == 320);
    }

    printf("== F) YATAY merkez durak — genişlik farkı 120 ↔ 104 ==\n");
    {
        // hedef 120x32 @ (369,320); sürüklenen 104x24 @ (240,320)
        // sol durak 369 / merkez durak 377 / sağ durak 385
        Rect btn1{ 369.0f, 320.0f, 489.0f, 352.0f };
        Rect g{ 373.0f, 320.0f, 477.0f, 344.0f };   // ham x=373
        Result r = Calc(g, &btn1, 1, FW, FH, 6.0f, +1, 0);
        // sol(-4) ↔ merkez(+4) beraberliği; sağa sürükleme → merkez ÇEKER
        ck("ham x=373, sağa → merkez X durak (dx=+4, çizgi x=429)",
           r.gx.active && FEQ(r.dx, 4.0f) && FEQ(r.gx.pos, 429.0f));
        g = Rect{ 377.0f, 320.0f, 481.0f, 344.0f }; // merkez tam hizada
        r = Calc(g, &btn1, 1, FW, FH, 6.0f, +1, 0);
        ck("ham x=377 → merkez X d=0 (yanyana, metinler aynı hizada)",
           r.gx.active && FEQ(r.dx, 0.0f) && FEQ(r.gx.pos, 429.0f));
    }

    printf("== G) TİTREME YOK — deterministik ==\n");
    {
        Rect btn1{ 369.0f, 320.0f, 489.0f, 352.0f };
        int first = FlowY_v812_new(320, +2, true, btn1, 24);
        bool same = true;
        for (int i = 0; i < 20; ++i)
            if (FlowY_v812_new(320, +2, true, btn1, 24) != first) same = false;
        ck("aynı girdi 20 çağrı → hep ORTA 324 (kesin, titreşimsiz)", same && first == 324);
    }

    printf("== H) Editör kaynağı — v8.12 entegrasyonu ==\n");
    ck("canvas.cpp: v8.12 akış notu (HAM konum)",
       HAS("src/canvas.cpp", "v8.12") && HAS("src/canvas.cpp", "HAM konum"));
    ck("canvas.cpp: snap adayı eksen başına okunuyor (snapX/snapY = sr.g?.active)",
       HAS("src/canvas.cpp", "snapX = sr.gx.active") && HAS("src/canvas.cpp", "snapY = sr.gy.active"));
    ck("canvas.cpp: snap varsa grid'i EZiyor (if (snapY) c->y += iy;)",
       HAS("src/canvas.cpp", "if (snapY) c->y += iy;") &&
       HAS("src/canvas.cpp", "if (snapX) c->x += ix;"));
    ck("canvas.cpp: snap YOKSA grid yuvarlaması sürüyor (else if (g_snapEnabled))",
       HAS("src/canvas.cpp", "else if (g_snapEnabled)"));
    ck("canvas.cpp: grid HAM'den hesaplanıyor (kv.second + d + GRID_SIZE)",
       HAS("src/canvas.cpp", "kv.second.first  + (int)d.x + GRID_SIZE / 2") &&
       HAS("src/canvas.cpp", "kv.second.second + (int)d.y + GRID_SIZE / 2"));
    ck("canvas.cpp: kılavuzlar UYGULANMIŞ konumdan toplanıyor",
       HAS("src/canvas.cpp", "k\304\261lavuzlar UYGULANMI\305\236"));
    ck("canvas.cpp: 120x32 + 104x24 senaryosu yorumda geçiyor (iz)",
       HAS("src/canvas.cpp", "120x32") && HAS("src/canvas.cpp", "104x24"));
    ck("snap.h: v8.12 SNAPLINE > GRID notu",
       HAS("src/snap.h", "v8.12") && HAS("src/snap.h", "SNAPLINE > GRID"));
    ck("canvas.cpp: ESKİ akışta grid ÖNCE idi — iz notu duruyor",
       HAS("src/canvas.cpp", "grid'i snap'ten \303\226NCE"));

    printf("\nSONUC: %d PASS, %d FAIL\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
