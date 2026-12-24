// ============================================================================
//  snap.h — v8.8 VS TARZI HİZALAMA KILAVUZLARI (snaplines) — saf mantık
//
//  Kullanıcı senaryosu (VS2019 C++/WinForms tasarımcı davranışı):
//    "Button1'i sürükleme modundayken yakınına sürüklediğimde, yakınsa onunla
//     AYNI HIZAYA koyuyor — x eksenindese x'e, y eksenindeyse y'ye hizalıyor."
//
//  Kural (WinForms/VS tasarımcıyla aynı):
//    * Sürüklenen GRUBUN (tek nesne ya da çoklu seçim birleşik kutusu)
//      sol / sağ / merkez X kenarları ile hedeflerin sol / sağ / merkez X'i
//      eşik (threshold) içindeyse → en yakın adaya YAPIŞIR (dx düzeltmesi)
//      ve dikey KILAVUZ ÇİZGİSİ çizilir.
//    * Aynısı Y ekseni için üst / alt / merkez (yatay çizgi).
//    * Form kenarları ve form merkezi de hedeftir (0, formW/2, formW...).
//    * Kenarlar tam çakışıkken (d=0) düzeltme 0'dır ama çizgi GÖSTERİLİR.
//    * Izgara (grid) yumuşatmasından SONRA uygulanır → hizalama kazanır
//      (VS davranışı: snapline > snap-to-grid).
//
//  Başlıksız/bağımlılıksız saf fonksiyon → tests/test_v88_logic.cpp
//  birim testlerinde doğrudan kullanılır.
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
    // bir eksen çifti adayı: grup kenarı g, hedef kenarı t.
    // d = t - g (grubun ne kadar sürüklenmesi gerektiği). |d| <= threshold
    // ise aday geçerli; en küçük |d| kazanır.
    struct Cand { bool ok = false; float d = 0, line = 0; };
    inline void Offer(Cand& best, float gEdge, float tEdge, float threshold) {
        float d = tEdge - gEdge;
        float ad = d < 0 ? -d : d;
        if (ad > threshold) return;                 // çok uzak — aday değil
        if (!best.ok || ad < (best.d < 0 ? -best.d : best.d)) { best.ok = true; best.d = d; best.line = tEdge; }
    }
} // namespace detail

// g        : sürüklenen grubun dikdörtgeni (güncel hedef konumu)
// tg       : hedef dikdörtgenler (diğer nesneler — AYNI koordinat uzayı)
// n        : hedef sayısı
// formW/H  : formun tasarım boyutu (kenar/merkez hedefi; 0 → form hedefi yok)
// threshold: yakınlık eşiği (piksel) — VS ~6-10 px
inline Result Calc(const Rect& g, const Rect* tg, int n, float formW, float formH,
                   float threshold = 6.0f) {
    Result res;
    const float gCx = (g.l + g.r) * 0.5f, gCy = (g.t + g.b) * 0.5f;

    detail::Cand bx, by;                             // en iyi X / Y adayları
    const Rect* bxT = nullptr;                       // hangi hedeften geldi (uzanım için)
    const Rect* byT = nullptr;
    bool bxForm = false, byForm = false;              // v8.8: en iyi aday FORM kenarından mı?
    for (int i = -1; i < n; ++i) {                   // -1: form pseudo-hedefi
        const Rect* t;
        Rect form;
        if (i < 0) {
            if (formW <= 0 || formH <= 0) continue;  // form hedefi istenmiyor
            form.l = 0; form.t = 0; form.r = formW; form.b = formH;
            t = &form;
        } else t = &tg[i];
        const float tCx = (t->l + t->r) * 0.5f, tCy = (t->t + t->b) * 0.5f;
        // X: sol↔sol, sağ↔sağ, merkez↔merkez (VS "aynı hiza" kuralı)
        float adBefore = bx.ok ? (bx.d < 0 ? -bx.d : bx.d) : threshold + 1;
        detail::Offer(bx, g.l,  t->l,  threshold);
        detail::Offer(bx, g.r,  t->r,  threshold);
        detail::Offer(bx, gCx,  tCx,   threshold);
        float adAfter = bx.ok ? (bx.d < 0 ? -bx.d : bx.d) : threshold + 1;
        if (adAfter < adBefore) { bxT = t; bxForm = (i < 0); }   // bu hedef öne geçirdi
        // Y: üst↔üst, alt↔alt, merkez↔merkez
        adBefore = by.ok ? (by.d < 0 ? -by.d : by.d) : threshold + 1;
        detail::Offer(by, g.t,  t->t,  threshold);
        detail::Offer(by, g.b,  t->b,  threshold);
        detail::Offer(by, gCy,  tCy,   threshold);
        adAfter = by.ok ? (by.d < 0 ? -by.d : by.d) : threshold + 1;
        if (adAfter < adBefore) { byT = t; byForm = (i < 0); }
    }

    // ---- X kılavuzu: dikey çizgi, uzanım = grup ∪ hedef (aynı hizada olan
    //      TÜM hedeflerle genişletilir — VS'de tek çizgi hepsini kapsar) ----
    if (bx.ok) {
        res.dx = bx.d;
        float lo = g.t, hi = g.b;
        if (bxT) { if (bxT->t < lo) lo = bxT->t; if (bxT->b > hi) hi = bxT->b; }
        for (int i = 0; i < n; ++i) {
            const Rect* t = &tg[i];
            float tCx = (t->l + t->r) * 0.5f;
            if ((t->l > bx.line ? t->l - bx.line : bx.line - t->l) < 0.5f ||
                (t->r > bx.line ? t->r - bx.line : bx.line - t->r) < 0.5f ||
                (tCx > bx.line ? tCx - bx.line : bx.line - tCx) < 0.5f) {
                if (t->t < lo) lo = t->t;
                if (t->b > hi) hi = t->b;
            }
        }
        // yapışma FORM kenarından geldiyse çizgi form boyunca uzanır;
        // nesne↔nesne hizasında yalnız İKİSİNİ kapsar (VS davranışı)
        if (bxForm && formH > 0) { if (0 < lo) lo = 0; if (formH > hi) hi = formH; }
        res.gx.active = true; res.gx.pos = bx.line; res.gx.from = lo; res.gx.to = hi;
    }
    // ---- Y kılavuzu: yatay çizgi ----
    if (by.ok) {
        res.dy = by.d;
        float lo = g.l, hi = g.r;
        if (byT) { if (byT->l < lo) lo = byT->l; if (byT->r > hi) hi = byT->r; }
        for (int i = 0; i < n; ++i) {
            const Rect* t = &tg[i];
            float tCy = (t->t + t->b) * 0.5f;
            if ((t->t > by.line ? t->t - by.line : by.line - t->t) < 0.5f ||
                (t->b > by.line ? t->b - by.line : by.line - t->b) < 0.5f ||
                (tCy > by.line ? tCy - by.line : by.line - tCy) < 0.5f) {
                if (t->l < lo) lo = t->l;
                if (t->r > hi) hi = t->r;
            }
        }
        if (byForm && formW > 0) { if (0 < lo) lo = 0; if (formW > hi) hi = formW; }
        res.gy.active = true; res.gy.pos = by.line; res.gy.from = lo; res.gy.to = hi;
    }
    return res;
}

} // namespace snap
