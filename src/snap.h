// ============================================================================
//  snap.h — v8.9 VS TARZI HİZALAMA KILAVUZLARI (snaplines) — saf mantık
//
//  Kullanıcı senaryosu (VS2019 C++/WinForms tasarımcı davranışı):
//    "Button1'i sürükleme modundayken yakınına sürüklediğimde, yakınsa onunla
//     AYNI HIZAYA koyuyor — x eksenindese x'e, y eksenindeyse y'ye hizalıyor."
//
//  v8.8 KURALI: sol/sağ/merkez X ve üst/alt/merkez Y "aynı hiza" adayları
//    arasından EN YAKIN kazanır; form kenarı/merkezi de hedeftir.
//
//  v8.9 — YÖN KURALI (kullanıcı: "bazı objeler alt kenara, bazıları üst kenara
//    göre hizalıyordu — eşitsizlik vardı; yukarı sürüklersem üst kenar, aşağı
//    sürüklersem alt kenar gibi olmalı"):
//    * Sürükleme yönü eksen başına hesaplanır (başlangıçtan ŞU ANA net fare
//      deltası; dirX/dirY ∈ {-1, 0, +1} — küçük ölü bölge 0 sayılır).
//    * YÖN KENARI BASKINDIR: yukarı sürüklerken ÜST↔ÜST, aşağı sürüklerken
//      ALT↔ALT (X'te sola → sol↔sol, sağa → sağ↔sağ) eşiği içindeyse O
//      kazanır — merkez veya öteki kenar daha yakın olsa bile. Böylece tek
//      yönlü bir sürükleme boyunca hizalanan kenar ASLA değişmez (v8.8'deki
//      üst↔merkez↔alt zıplaması — kullanıcının "eşitsizlik" şikâyeti — yok).
//    * Yön kenarı hiçbir hedefte eşiğin DIŞINDAYSa: v8.8 düşüşü — kalan
//      adaylar (öteki kenar + merkez) arasından en yakın kazanır. (VS/x2
//      senaryosu korunur: sağa sürüklerken SOL kenarlar yine hizalanabilir.)
//    * Eksende net hareket yoksa (dir=0): v8.8'in saf "en yakın kazanır"ı.
//    * Beraberlikte (|d| neredeyse eşit): merkez > min kenar > max kenar;
//      aynı türdeyse form önce, sonra hedef sırası (kesin, titreşimsiz).
//    * Form kenarları ve form merkezi de hedeftir ve yön kuralına uyar.
//    * Kenarlar tam çakışıkken (d=0) düzeltme 0'dır ama çizgi GÖSTERİLİR.
//    * Izgara (grid) yumuşatmasından SONRA uygulanır → hizalama kazanır
//      (VS davranışı: snapline > snap-to-grid).
//    * Hedef dikdörtgeni adayda DEĞERLE saklanır (v8.8'de form pseudo-
//      hedefine sızan işaretçi döngü dışında okunuyordu — tanımsız davranış
//      riski vardı; v8.9'da kapatıldı).
//
//  v8.10 — ÇOKLU KILAVUZ + MERKEZ ERİŞİMİ (kullanıcı: "aynı boyutlardaki
//    butonlarda TEK çizgi gözüküyor — yataydaysa hem ÜST hem ALT, dikeydeyse
//    hem SOL hem SAĞ çizgi görünsün" + "otomatik eşitleme x/y'ye değil
//    ORTAYA da olsun — label yazısı ile button yazısı aynı hatta görünsün"):
//    * Collect(): düzeltmesi UYGULANMIŞ grubu hedeflerle tarar — eps içindeki
//      HER eşleşen kenar/merkez çifti için AYRI kılavuz çizgisi üretir.
//      Eş boyutlu nesnelerde üst+alt (ve sol+sağ) çizgilerin İKİSİ de çıkar.
//    * Merkez hattı, aynı eksende İKİ kenar çizgisi de aktifse bastırılır
//      (eş boyutta tam ortadan geçer — gürültü olur; VS davranışı).
//    * Dirs(): ölü bölge (±1.5 px) + BİRİNCİL EKSEN kuralı — sürükleme
//      BASKIN eksende yönlü kalır, zayıf eksen "hareketsiz" sayılır.
//      Böylece yatay sürükleme sırasındaki küçük dikey kayma, alt/üst kenar
//      dikdatörlüğünü ele geçirmez → MERKEZ Y hizası (label yazısı ↔ button
//      yazısı) devreye GİREBİLİR. Saf dikey sürüklemede yön kuralı aynen sürer.
//
//  v8.11 — SIRALI İLERLEME + ORTA ARA DURAK (kullanıcı: "üst konuma eşitledikten
//    sonra biraz aşağı kaydırınca ALT değil ORTA'yı ayarlatsın; yine aşağı
//    indirirsem ALT kenarı ayarlatsın; aşağıdan yukarı da AYNI ŞEKİLDE — orta
//    olayını öğrensin"; senaryo: 120x24 @ (240,320) + 120x32 @ (369,320) →
//    duraklar 320 üst / 324 orta / 328 alt):
//    * v8.9'un "YÖN KENARI BASKINDIR" kuralı KALDIRILDI — yön kenarı, merkez
//      ve öteki kenardan DAHA UZAK olsa bile kazanıyordu; bu yüzden üst hizadan
//      aşağı sürüklerken ORTA durak ATLANIYORDU (kullanıcının "eksiklik"
//      dediği şey tam olarak buydu).
//    * YENİ KURAL: eşiği içindeki adaylardan EN YAKIN kazanır (v8.8 özü geri).
//      Beraberlikte (±0.01) öncelik sırası:
//        (1) YÖN — sürükleme yönüne UYUMLU aday (grubu o yöne ÇEKEN, d ile
//            aynı işaretli) geri ÇEKEN adayı ezer (v8.9'un "eşitlik" talebi
//            BERABERLİKTE yaşar: 326'dan aşağı → ALT, 326'dan yukarı → ORTA);
//        (2) merkez > min kenar > max kenar (KindPrio — v8.8'den);
//        (3) form hedefi önce.
//      Böylece sürükledikçe duraklar SIRAYLA devreye girer: üst → orta → alt
//      (aşağıda) ve alt → orta → üst (yukarıda); hiçbir durak ATLANMAZ, hiçbir
//      konumda sonuç TİTREMEZ (deterministik).
//    * dirX/dirY canvas'tan gelmeye DEVAM EDER — ama artık aday ELEMEZ,
//      yalnız BERABERLİKLERİ çözer (x2 senaryosu ve v8.8 düşüşü aynen sürer).
//
//  v8.12 — SNAPLINE > GRID (kullanıcı: "boyutlar buton1 120x32, buton2 104x24
//    olunca ORTALAMA olmuyor — sadece üst ve alt kenar oluyor; ORTA da
//    olabilmeli"; GERÇEK kullanımda ızgara snap'i AÇIK):
//    * KÖK NEDEN canvas'taydı (snap.h değil): ızgara yuvarlaması snap
//      hesabından ÖNCE uygulanıyordu. GRID_SIZE=8'de g.t daima 8'in katına
//      yuvarlanıyor; 32/24 yükseklik farkında ORTA durak = üst + 4 = 324
//      (8'in katı DEĞİL) olduğundan HAM fare oraya asla varamıyor, üst(320)
//      ve alt(328) durakları d=0 ile kazanıyordu. v8.11 E2E testleri
//      "snap off" ile yapıldığından bu eksik testte görünmüyordu.
//    * ÇÖZÜM (canvas.cpp v8.12 akışı): 1) HAM konum (grid'siz) uygula;
//      2) snap adaylarını HAM konumdan hesapla; 3) o eksende aday VARSA
//      snap düzeltmesini uygula ve grid'i EZ (VS: snapline > snap-to-grid),
//      aday YOKSA klasik grid yuvarlaması. Böylece grid'e uymayan duraklar
//      (324, 316, ...) da SIRALI durak ilerlemesine katılır.
//    * snap.h (bu dosya) DEĞİŞMEDİ — Calc/Dirs/Collect mantığı v8.11'deki
//      gibi; yalnız çağıran taraf (canvas.cpp) düzeltildi.
//
//  v8.13 — BOYUTLANDIRMA HİZALAMASI (kullanıcı: "nesneyi büyütürken de
//    küçültürken de hizalayabileyim — yan yana duran 2 buton var, alt kenardan
//    büyütürken yanındaki butonun hizasına hizalanabilsin; aynı şekilde
//    küçültürken de; yalnız alt/alt-çapraz değil TÜM kenar ve köşelerde
//    olabilmeli"):
//    * CalcResize(): hareketli TUTAMAÇ KENARI, hedeflerin aynı eksendeki ÜÇ
//      hattına (min kenar / merkez / max kenar) yapışabilir — alt kenardan
//      büyütürken komşunun ALT kenarına (aynı hiza), ÜST kenarına (üstüste
//      dizilim) VE merkez hattına (ortalamaya) hizalanır. Sabit kenar aday
//      DEĞİLDİR (yalnız hareketli kenar hizalanır).
//    * Beraberlikte öncelik: (1) sürükleme yönünü ÇEKEN aday, (2) AYNI kenar
//      > KARŞI kenar > merkez (RKindPrio), (3) form hedefi önce.
//    * canvas.cpp ApplyHandle: ham kenarlar → CalcResize → hizalanan eksende
//      grid EZİLİR (v8.12 kuralı), hizalanmayan eksende grid yuvarlaması.
//      ALT basılıyken kapalı (VS); kılavuz çizgisi hareketli kenarın
//      hizalandığı hatta çizilir (merkez hattı → turuncu yuvası).
//
//  Başlıksız/bağımlılıksız saf fonksiyon → tests/test_v88_logic.cpp,
//  tests/test_v89_logic.cpp, tests/test_v810_logic.cpp,
//  tests/test_v811_logic.cpp, tests/test_v812_logic.cpp ve
//  tests/test_v813_logic.cpp birim testlerinde doğrudan kullanılır.
// ============================================================================
#pragma once

namespace snap {

struct Rect { float l = 0, t = 0, r = 0, b = 0; };   // l<r, t<b (form-göreli)

// çizilecek kılavuz çizgisi (girdilerle AYNI koordinat uzayında)
struct Guide {
    bool  active = false;    // bu eksende yapışma var mı (çizgi çizilsin mi)
    float pos    = 0;        // çizginin sabit ekseni (dikey çizgi → x, yatay → y)
    float from   = 0, to = 0;// çizginin uzanımı (diğer eksen)
};

struct Result {
    float dx = 0, dy = 0;    // gruba uygulanacak hizalama düzeltmesi
    Guide gx, gy;            // dikey (x hizalı) / yatay (y hizalı) kılavuzlar
};

namespace detail {

    inline float AbsF(float v) { return v < 0 ? -v : v; }

    // aday "türü": 0 = min kenar (sol/üst), 1 = merkez, 2 = max kenar (sağ/alt)
    inline int KindPrio(int kind) { return kind == 1 ? 0 : (kind == 0 ? 1 : 2); }

    struct Cand {
        bool  ok   = false;
        float d    = 0;      // tEdge - gEdge (grubun ne kadar sürüklenmesi gerekir)
        float line = 0;      // kılavuz çizgisinin sabit ekseni (hedef kenarı)
        int   kind = 0;      // 0/1/2 (bkz. KindPrio)
        bool  form = false;  // form pseudo-hedefinden mi geldi
        Rect  t{};           // hedef dikdörtgeni — DEĞERLE (kopya; scope güvenli)
    };

    // d sürükleme YÖNÜNE uyumlu mu? (dir>0: d>0 çeker; dir<0: d<0 çeker)
    // v8.11: tam çakışma (d≈0) yön kaydı sayılmaz — nötr kabul edilir.
    inline bool PullsWithDir(float d, int dir) {
        return (dir > 0 && d > 0.001f) || (dir < 0 && d < -0.001f);
    }

    // Havuza aday sun: |d| <= threshold ise geçerlidir. Daha yakınsa değiştir;
    // beraberlikte (±0.01) v8.11 sırası:
    //   (1) YÖN — sürükleme yönüne UYUMLU (çeken) aday, GERİ çeken adayı ezer
    //       (320 hizasından +2 px aşağıda üst↔orta beraberliği → ORTA kazanır:
    //       kullanıcı "üstten aşağı önce ORTA'ya otursun" dedi);
    //   (2) tür önceliği merkez > min > max (KindPrio);
    //   (3) form hedefi önce.
    inline void Offer(Cand& best, float gEdge, float tEdge, float threshold,
                      int kind, bool form, const Rect& t, int dir = 0) {
        float d  = tEdge - gEdge;
        float ad = AbsF(d);
        if (ad > threshold) return;                        // çok uzak — aday değil
        if (!best.ok) { best.ok = true; best.d = d; best.line = tEdge; best.kind = kind; best.form = form; best.t = t; return; }
        float bad = AbsF(best.d);
        if (ad < bad - 0.01f) { best.ok = true; best.d = d; best.line = tEdge; best.kind = kind; best.form = form; best.t = t; return; }
        if (ad < bad + 0.01f) {                            // beraberlik — v8.11
            bool cAhead = PullsWithDir(d, dir);
            bool bAhead = PullsWithDir(best.d, dir);
            bool take = false;
            if (cAhead != bAhead) take = cAhead;           // (1) yön: çeken kazanır
            else {                                          // (2)+(3) v8.8 kuralı
                int pn = KindPrio(kind), po = KindPrio(best.kind);
                take = (pn < po) || (pn == po && form && !best.form);
            }
            if (take) { best.ok = true; best.d = d; best.line = tEdge; best.kind = kind; best.form = form; best.t = t; }
        }
    }

    // Kılavuz uzanımı: grup ∪ kazanan hedef ∪ AYNI çizgiyi paylaşan TÜM hedefler
    // (VS'de tek çizgi hepsini kapsar). Kazanan FORM ise çizgi form boyunca.
    //   vertical=true  → X ekseni kazananı: dikey çizgi, uzanım dikeyde (t..b)
    //   vertical=false → Y ekseni kazananı: yatay çizgi, uzanım yatayda (l..r)
    inline void ExtendGuide(Guide& g, float line, const Rect& grp, const Cand& win,
                            const Rect* tg, int n, bool vertical, float formOther) {
        float lo, hi;
        if (vertical) {
            lo = grp.t; hi = grp.b;
            if (win.t.t < lo) lo = win.t.t;
            if (win.t.b > hi) hi = win.t.b;
            for (int i = 0; i < n; ++i) {
                const Rect& t = tg[i];
                float tCx = (t.l + t.r) * 0.5f;
                if (AbsF(t.l - line) < 0.5f || AbsF(t.r - line) < 0.5f ||
                    AbsF(tCx - line) < 0.5f) {
                    if (t.t < lo) lo = t.t;
                    if (t.b > hi) hi = t.b;
                }
            }
        } else {
            lo = grp.l; hi = grp.r;
            if (win.t.l < lo) lo = win.t.l;
            if (win.t.r > hi) hi = win.t.r;
            for (int i = 0; i < n; ++i) {
                const Rect& t = tg[i];
                float tCy = (t.t + t.b) * 0.5f;
                if (AbsF(t.t - line) < 0.5f || AbsF(t.b - line) < 0.5f ||
                    AbsF(tCy - line) < 0.5f) {
                    if (t.l < lo) lo = t.l;
                    if (t.r > hi) hi = t.r;
                }
            }
        }
        // yapışma FORM kenarından geldiyse çizgi form boyunca uzanır;
        // nesne↔nesne hizasında yalnız İKİSİNİ kapsar (VS davranışı)
        if (win.form && formOther > 0) { if (0 < lo) lo = 0; if (formOther > hi) hi = formOther; }
        g.active = true; g.pos = line; g.from = lo; g.to = hi;
    }

} // namespace detail

// g        : sürüklenen grubun dikdörtgeni (güncel hedef konumu)
// tg       : hedef dikdörtgenler (diğer nesneler — AYNI koordinat uzayı)
// n        : hedef sayısı
// formW/H  : formun tasarım boyutu (kenar/merkez hedefi; 0 → form hedefi yok)
// threshold: yakınlık eşiği (piksel) — VS ~6-10 px
// dirX/dirY (v8.11): o eksende NET sürükleme yönü; -1 = sol/yukarı,
//   +1 = sağ/aşağı, 0 = belirsiz (ölü bölge). v8.9'da yön kenarını ZORLA
//   kazandırıyordu (ORTA durak atlanıyordu); v8.11'de TÜM adaylar tek havuzda
//   yarışır, EN YAKIN kazanır, yön YALNIZCA beraberlikleri (±0.01) çözer:
//   sürükleme yönüne ÇEKEN aday geri çekene üstün gelir → üst→orta→alt
//   SIRALI durak ilerlemesi (kullanıcının 320/324/328 senaryosu).
inline Result Calc(const Rect& g, const Rect* tg, int n, float formW, float formH,
                   float threshold = 6.0f, int dirX = 0, int dirY = 0) {
    Result res;
    const float gCx = (g.l + g.r) * 0.5f, gCy = (g.t + g.b) * 0.5f;

    // v8.11: her eksende TEK havuz — TÜM adaylar (sol/merkez/sağ ve
    // üst/merkez/alt) arasından EN YAKIN kazanır; dir yalnız beraberlikte bağlar
    detail::Cand xAll, yAll;

    for (int i = -1; i < n; ++i) {                   // -1: form pseudo-hedefi
        const Rect* t;
        Rect form;
        if (i < 0) {
            if (formW <= 0 || formH <= 0) continue;  // form hedefi istenmiyor
            form.l = 0; form.t = 0; form.r = formW; form.b = formH;
            t = &form;
        } else t = &tg[i];
        const bool  isForm = (i < 0);
        const float tCx = (t->l + t->r) * 0.5f, tCy = (t->t + t->b) * 0.5f;

        // ---- X adayları: sol↔sol (k0), merkez (k1), sağ↔sağ (k2) ----
        detail::Offer(xAll, g.l,  t->l,  threshold, 0, isForm, *t, dirX);
        detail::Offer(xAll, g.r,  t->r,  threshold, 2, isForm, *t, dirX);
        detail::Offer(xAll, gCx,  tCx,   threshold, 1, isForm, *t, dirX);

        // ---- Y adayları: üst↔üst (k0), merkez (k1), alt↔alt (k2) ----
        detail::Offer(yAll, g.t,  t->t,  threshold, 0, isForm, *t, dirY);
        detail::Offer(yAll, g.b,  t->b,  threshold, 2, isForm, *t, dirY);
        detail::Offer(yAll, gCy,  tCy,   threshold, 1, isForm, *t, dirY);
    }

    // kazanan: en yakın aday (v8.11); dir beraberlikleri Offer içinde çözdü
    if (xAll.ok) { res.dx = xAll.d; detail::ExtendGuide(res.gx, xAll.line, g, xAll, tg, n, true,  formH); }
    if (yAll.ok) { res.dy = yAll.d; detail::ExtendGuide(res.gy, yAll.line, g, yAll, tg, n, false, formW); }
    return res;
}

// ----------------------------------------------------------------------------
// v8.10 — EKSEN BAŞINA KILAVUZ TAKIMI
//   e[0] = min kenar (sol/üst), e[1] = merkez, e[2] = max kenar (sağ/alt)
// ----------------------------------------------------------------------------
struct GuideSet { Guide e[3]; };

// v8.10 — sürükleme yönü: ölü bölge + BİRİNCİL EKSEN kuralı.
//   netDX/netDY: sürükleme BAŞINDAN ŞU ANA net fare deltası (eksen başına).
//   dead  : ölü bölge (px) — daha küçük net hareket "yön YOK" sayılır.
//   ratio : baskınlık çarpanı — iki eksen de hareketliyse |güçlü| >=
//           ratio*|zayıf| ise ZAYIF eksenin yönü sıfırlanır (yön dikdatörlüğü
//           yalnız sürüklemede kasıtlı olan BASKİN eksende geçerli).
//   Sonuç: -1 = sol/yukarı, +1 = sağ/aşağı, 0 = belirsiz (saf v8.8 kuralı).
//   Kullanıcı senaryosu: label'i butonun YANINA yatay sürüklerken elle
//   gelen 3-4 px'lik dikey kayma ALT/ÜST kenarı dayatmasın → merkez Y
//   hizası (metin ↔ metin) devreye girebilsin.
inline void Dirs(float netDX, float netDY, int* outDX, int* outDY,
                 float dead = 1.5f, float ratio = 2.0f) {
    int dx = 0, dy = 0;
    if      (netDX < -dead) dx = -1;
    else if (netDX >  dead) dx = +1;
    if      (netDY < -dead) dy = -1;
    else if (netDY >  dead) dy = +1;
    if (dx != 0 && dy != 0) {                    // iki eksen de hareketli
        float ax = detail::AbsF(netDX), ay = detail::AbsF(netDY);
        if      (ax >= ay * ratio) dy = 0;       // yatay sürükleme → Y serbest
        else if (ay >= ax * ratio) dx = 0;       // dikey sürükleme → X serbest
    }
    if (outDX) *outDX = dx;
    if (outDY) *outDY = dy;
}

// v8.10 — UYGULANMIŞ hizalamanın TÜM kılavuz çizgilerini topla.
//   g       : düzeltmesi UYGULANMIŞ (tamsayı) grup dikdörtgeni
//   tg/n    : hedef dikdörtgenler (form-göreli)
//   formW/H : form boyutu (0 → form hedefi yok)
//   eps     : eşleşme payı (0.75 px — tamsayı yuvarlamayı tolere eder)
//   outGx   : dikey çizgiler (x hizalı): sol / merkez / sağ
//   outGy   : yatay çizgiler (y hizalı): üst / merkez / alt
//   Çizgi konumu GRUBUN hizalanmış kenarıdır; uzanım = grup ∪ aynı hattı
//   paylaşan TÜM hedefler; form kenarına/merkezine eşleşme form boyunca uzar.
//   Merkez hattı, aynı eksende İKİ kenar çizgisi de varsa bastırılır
//   (eş boyut: üst+alt zaten çizili — ortadaki hat gürültü olur).
inline void Collect(const Rect& g, const Rect* tg, int n, float formW, float formH,
                    float eps, GuideSet& outGx, GuideSet& outGy) {
    outGx = GuideSet{}; outGy = GuideSet{};
    const float gCx = (g.l + g.r) * 0.5f, gCy = (g.t + g.b) * 0.5f;
    const float geX[3] = { g.l, gCx, g.r };      // grup kenar/merkez X'leri
    const float geY[3] = { g.t, gCy, g.b };      // grup kenar/merkez Y'leri
    for (int kind = 0; kind < 3; ++kind) {
        // ---- X ekseni: dikey çizgi x=geX[kind]; uzanım dikeyde (t..b) ----
        {
            float lo = g.t, hi = g.b; bool any = false, formHit = false;
            if (formW > 0 && formH > 0) {
                const float fe[3] = { 0.0f, formW * 0.5f, formW };
                if (detail::AbsF(fe[kind] - geX[kind]) <= eps) { any = true; formHit = true; }
            }
            for (int i = 0; i < n; ++i) {
                const float te = kind == 0 ? tg[i].l : (kind == 2 ? tg[i].r
                                  : (tg[i].l + tg[i].r) * 0.5f);
                if (detail::AbsF(te - geX[kind]) <= eps) {
                    any = true;
                    if (tg[i].t < lo) lo = tg[i].t;
                    if (tg[i].b > hi) hi = tg[i].b;
                }
            }
            if (any) {
                if (formHit && formH > 0) { if (0 < lo) lo = 0; if (formH > hi) hi = formH; }
                outGx.e[kind].active = true;
                outGx.e[kind].pos    = geX[kind];
                outGx.e[kind].from   = lo;
                outGx.e[kind].to     = hi;
            }
        }
        // ---- Y ekseni: yatay çizgi y=geY[kind]; uzanım yatayda (l..r) ----
        {
            float lo = g.l, hi = g.r; bool any = false, formHit = false;
            if (formW > 0 && formH > 0) {
                const float fe[3] = { 0.0f, formH * 0.5f, formH };
                if (detail::AbsF(fe[kind] - geY[kind]) <= eps) { any = true; formHit = true; }
            }
            for (int i = 0; i < n; ++i) {
                const float te = kind == 0 ? tg[i].t : (kind == 2 ? tg[i].b
                                  : (tg[i].t + tg[i].b) * 0.5f);
                if (detail::AbsF(te - geY[kind]) <= eps) {
                    any = true;
                    if (tg[i].l < lo) lo = tg[i].l;
                    if (tg[i].r > hi) hi = tg[i].r;
                }
            }
            if (any) {
                if (formHit && formW > 0) { if (0 < lo) lo = 0; if (formW > hi) hi = formW; }
                outGy.e[kind].active = true;
                outGy.e[kind].pos    = geY[kind];
                outGy.e[kind].from   = lo;
                outGy.e[kind].to     = hi;
            }
        }
    }
    // eş boyut baskısı: iki kenar hattı da çiziliyken merkez hattı gürültüdür
    if (outGx.e[0].active && outGx.e[2].active) outGx.e[1].active = false;
    if (outGy.e[0].active && outGy.e[2].active) outGy.e[1].active = false;
}

// ----------------------------------------------------------------------------
// v8.13 — BOYUTLANDIRMA HİZALAMASI: hareketli tutamaç kenarı hedef hatlarına
//   yapışır. dxL/dxR/dyT/dyB → İLGİLİ HAREKETLİ KENARA eklenir (sabit kenar
//   ASLA itilmez); sxL/... → o kenar hizalandı (çağıran o eksende grid'i EZER).
// ----------------------------------------------------------------------------
struct ResizeResult {
    float dxL = 0, dxR = 0, dyT = 0, dyB = 0;               // hareketli kenar düzeltmeleri
    bool  sxL = false, sxR = false, syT = false, syB = false; // kenar hizalandı mı
    Guide gx, gy;                                            // kılavuz çizgileri
    int   gxKind = 0, gyKind = 0;                            // hedef HAT türü → renk yuvası
};

namespace detail {

    // boyutlandırmada hedef hattı önceliği: AYNI kenar > KARŞI kenar > merkez
    //   alt kenardan büyütürken komşunun ALT'ı (aynı) → ÜST'ü (üstüste dizilim)
    //   → merkezi (ortalamaya) sırasıyla önceliklidir.
    inline int RKindPrio(int myKind, int tKind) {
        if (myKind == tKind) return 0;
        if (myKind + tKind == 2) return 1;   // 0↔2: min↔max (alt↔üst, sol↔sağ)
        return 2;                            // merkez
    }

    // Offer'ın boyutlandırma ikizi — beraberlikte:
    //   (1) yön: sürükleme yönünü ÇEKEN aday geri çekeni ezer (v8.11 ruhu)
    //   (2) RKindPrio: aynı kenar > karşı kenar > merkez
    //   (3) form hedefi önce
    inline void OfferR(Cand& best, float gEdge, float tEdge, float threshold,
                       int tKind, bool form, const Rect& t, int myKind, int dir) {
        float d = tEdge - gEdge;
        float ad = AbsF(d);
        if (ad > threshold) return;
        if (!best.ok) { best.ok = true; best.d = d; best.line = tEdge; best.kind = tKind; best.form = form; best.t = t; return; }
        float bad = AbsF(best.d);
        if (ad < bad - 0.01f) { best.ok = true; best.d = d; best.line = tEdge; best.kind = tKind; best.form = form; best.t = t; return; }
        if (ad < bad + 0.01f) {
            bool cAhead = PullsWithDir(d, dir);
            bool bAhead = PullsWithDir(best.d, dir);
            bool take = false;
            if (cAhead != bAhead) take = cAhead;
            else {
                int pn = RKindPrio(myKind, tKind), po = RKindPrio(myKind, best.kind);
                take = (pn < po) || (pn == po && form && !best.form);
            }
            if (take) { best.ok = true; best.d = d; best.line = tEdge; best.kind = tKind; best.form = form; best.t = t; }
        }
    }

} // namespace detail

// g: SÜRÜKLENEN (ham, grid'siz) grup dikdörtgeni — form-göreli
// mvL/mvT/mvR/mvB: tutamaç bu kenarı hareket ettiriyor mu (0=TL,1=T,2=TR,3=R,
//   4=BR,5=B,6=BL,7=L; köşeler iki eksen)
inline ResizeResult CalcResize(const Rect& g, bool mvL, bool mvT, bool mvR, bool mvB,
                               const Rect* tg, int n, float formW, float formH,
                               float threshold = 6.0f, int dirX = 0, int dirY = 0) {
    ResizeResult r;
    // ---- X ekseni: hareketli SOL ya da SAĞ kenar ----
    if (mvL || mvR) {
        int   myKind = mvR ? 2 : 0;
        float myEdge = mvR ? g.r : g.l;
        detail::Cand best;
        for (int i = -1; i < n; ++i) {                   // -1: form pseudo-hedefi
            const Rect* t; Rect form;
            if (i < 0) {
                if (formW <= 0 || formH <= 0) continue;
                form.l = 0; form.t = 0; form.r = formW; form.b = formH;
                t = &form;
            } else t = &tg[i];
            const bool  isForm = (i < 0);
            const float tCx = (t->l + t->r) * 0.5f;
            // hareketli kenar ↔ hedefin ÜÇ hattı (sol / merkez / sağ)
            detail::OfferR(best, myEdge, t->l, threshold, 0, isForm, *t, myKind, dirX);
            detail::OfferR(best, myEdge, tCx, threshold, 1, isForm, *t, myKind, dirX);
            detail::OfferR(best, myEdge, t->r, threshold, 2, isForm, *t, myKind, dirX);
        }
        if (best.ok) {
            if (mvR) { r.sxR = true; r.dxR = best.d; }
            else     { r.sxL = true; r.dxL = best.d; }
            detail::ExtendGuide(r.gx, best.line, g, best, tg, n, true, formH);
            r.gxKind = best.kind;
        }
    }
    // ---- Y ekseni: hareketli ÜST ya da ALT kenar ----
    if (mvT || mvB) {
        int   myKind = mvB ? 2 : 0;
        float myEdge = mvB ? g.b : g.t;
        detail::Cand best;
        for (int i = -1; i < n; ++i) {
            const Rect* t; Rect form;
            if (i < 0) {
                if (formW <= 0 || formH <= 0) continue;
                form.l = 0; form.t = 0; form.r = formW; form.b = formH;
                t = &form;
            } else t = &tg[i];
            const bool  isForm = (i < 0);
            const float tCy = (t->t + t->b) * 0.5f;
            detail::OfferR(best, myEdge, t->t, threshold, 0, isForm, *t, myKind, dirY);
            detail::OfferR(best, myEdge, tCy, threshold, 1, isForm, *t, myKind, dirY);
            detail::OfferR(best, myEdge, t->b, threshold, 2, isForm, *t, myKind, dirY);
        }
        if (best.ok) {
            if (mvB) { r.syB = true; r.dyB = best.d; }
            else     { r.syT = true; r.dyT = best.d; }
            detail::ExtendGuide(r.gy, best.line, g, best, tg, n, false, formW);
            r.gyKind = best.kind;
        }
    }
    return r;
}

} // namespace snap
