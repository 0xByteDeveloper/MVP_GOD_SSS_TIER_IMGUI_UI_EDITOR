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
//  Başlıksız/bağımlılıksız saf fonksiyon → tests/test_v88_logic.cpp ve
//  tests/test_v89_logic.cpp birim testlerinde doğrudan kullanılır.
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

    // Havuza aday sun: |d| <= threshold ise geçerlidir. Daha yakınsa değiştir;
    // beraberlikte (±0.01) tür önceliği merkez > min > max, sonra form önce.
    inline void Offer(Cand& best, float gEdge, float tEdge, float threshold,
                      int kind, bool form, const Rect& t) {
        float d  = tEdge - gEdge;
        float ad = AbsF(d);
        if (ad > threshold) return;                        // çok uzak — aday değil
        if (!best.ok) { best.ok = true; best.d = d; best.line = tEdge; best.kind = kind; best.form = form; best.t = t; return; }
        float bad = AbsF(best.d);
        if (ad < bad - 0.01f) { best.ok = true; best.d = d; best.line = tEdge; best.kind = kind; best.form = form; best.t = t; return; }
        if (ad < bad + 0.01f) {                            // beraberlik — öncelik
            int pn = KindPrio(kind), po = KindPrio(best.kind);
            if (pn < po || (pn == po && form && !best.form)) {
                best.ok = true; best.d = d; best.line = tEdge; best.kind = kind; best.form = form; best.t = t;
            }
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
// dirX/dirY (v8.9): o eksende NET sürükleme yönü; -1 = sol/yukarı,
//   +1 = sağ/aşağı, 0 = belirsiz (ölü bölge / saf v8.8 kuralı).
//   Yön kenarı eşiği içindeyse o kenar KESİN kazanır ("yukarı sürüklersem
//   üst kenar"); yön kenarı hiçbir hedefte yakında değilse v8.8'in
//   "en yakın aday"ı devreye girer (x2 senaryosu korunur).
inline Result Calc(const Rect& g, const Rect* tg, int n, float formW, float formH,
                   float threshold = 6.0f, int dirX = 0, int dirY = 0) {
    Result res;
    const float gCx = (g.l + g.r) * 0.5f, gCy = (g.t + g.b) * 0.5f;

    // her eksende İKİ havuz:
    //   Dir — yalnız YÖN kenarı adayları (dir=0 ikincide de boş kalır)
    //   All — TÜM adaylar (dir=0 → doğrudan bu kazanır; dir≠0 ve Dir boşsa düşüş)
    detail::Cand xDir, xAll, yDir, yAll;
    const int xDirKind = dirX < 0 ? 0 : (dirX > 0 ? 2 : -1);   // 0=sol, 2=sağ
    const int yDirKind = dirY < 0 ? 0 : (dirY > 0 ? 2 : -1);   // 0=üst, 2=alt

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
        detail::Offer(xAll, g.l,  t->l,  threshold, 0, isForm, *t);
        detail::Offer(xAll, g.r,  t->r,  threshold, 2, isForm, *t);
        detail::Offer(xAll, gCx,  tCx,   threshold, 1, isForm, *t);
        if (xDirKind == 0) detail::Offer(xDir, g.l, t->l, threshold, 0, isForm, *t);
        if (xDirKind == 2) detail::Offer(xDir, g.r, t->r, threshold, 2, isForm, *t);

        // ---- Y adayları: üst↔üst (k0), merkez (k1), alt↔alt (k2) ----
        detail::Offer(yAll, g.t,  t->t,  threshold, 0, isForm, *t);
        detail::Offer(yAll, g.b,  t->b,  threshold, 2, isForm, *t);
        detail::Offer(yAll, gCy,  tCy,   threshold, 1, isForm, *t);
        if (yDirKind == 0) detail::Offer(yDir, g.t, t->t, threshold, 0, isForm, *t);
        if (yDirKind == 2) detail::Offer(yDir, g.b, t->b, threshold, 2, isForm, *t);
    }

    // kazanan: yön kenarı havuzu DOLUysa o (v8.9 yön kuralı);
    // boşsa tüm adaylar arasından en yakın (v8.8 kuralı — düşüş)
    detail::Cand wx = xDir.ok ? xDir : xAll;
    detail::Cand wy = yDir.ok ? yDir : yAll;
    if (wx.ok) { res.dx = wx.d; detail::ExtendGuide(res.gx, wx.line, g, wx, tg, n, true,  formH); }
    if (wy.ok) { res.dy = wy.d; detail::ExtendGuide(res.gy, wy.line, g, wy, tg, n, false, formW); }
    return res;
}

} // namespace snap
