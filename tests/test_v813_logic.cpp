// ============================================================================
//  test_v813_logic.cpp — v8.13 doğrulamaları
//   A) BOYUTLANDIRMA HİZALAMASI (kullanıcı: "nesneyi büyütürken de küçültürken
//      de hizalayabileyim — yan yana 2 buton, alt kenardan büyütürken yanındaki
//      butonun hizasına hizalanabilsin; TÜM kenar/köşelerde olsun")
//   B) ESKİ davranış (grid'li resize, snap YOK) vs YENİ akış (v8.13)
//   C) KULLANICI x2 — rakip AI analizinin tespitleri (codegen):
//      ListBox SelectionChanged / Menu Commands / eksik olaylar / FontRef /
//      RadioButton grubu — kaynak işaretleri + ÜRETİM kanıtı
//   D) Katalog↔codegen olay guard'ı: katalogda görünen HER olay, codegen'de
//      bir bağlama desenine sahip olmalı (rakibin önerisi)
//   E) Üretilen Global.h + Form1.cpp gerçek Mingw sözdizim derlemesi
// ============================================================================
#include "../src/snap.h"
#include "../src/imgod.h"
#include "../src/sdkint.h"
#include "../src/projmgr.h"
#include "../src/codegen.h"
#include "../src/forms.h"
#include "../src/model.h"
#include "../src/catalog.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
#include <unistd.h>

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
// A) snap::CalcResize birim testleri
// ---------------------------------------------------------------------------
static void TestCalcResize() {
    using namespace snap;
    printf("== A) CalcResize — boyutlandırma hizalaması ==\n");
    const float FW = 800.0f, FH = 600.0f;

    // KULLANICI SENARYOSU: button1 104x24 @ (240,320) BOYUTLANIYOR (alt kenar),
    // button2 120x32 @ (369,320) YAN YANA hedef. Hedef hatları (Y):
    // üst 320 / merkez 336 / alt 352.
    Rect btn2{ 369.0f, 320.0f, 489.0f, 352.0f };
    auto RzB = [&](float bottom, int dirY) {     // alt kenar hareketli
        Rect g{ 240.0f, 320.0f, 344.0f, bottom };
        return CalcResize(g, false, false, false, true, &btn2, 1, FW, FH, 6.0f, 0, dirY);
    };
    {
        // ham alt 350: hedef ALT 352 d=+2 — aynı kenar kazanır
        ResizeResult r = RzB(350.0f, +1);
        ck("alt kenardan büyütme → komşunun ALT hattı (dyB=+2, çizgi y=352)",
           r.syB && FEQ(r.dyB, 2.0f) && r.gy.active && FEQ(r.gy.pos, 352.0f));
        ck("kılavuz yuvası: aynı kenar → MAVİ yuva (gyKind=2)", r.gyKind == 2);
        // ham alt 334: hedef MERKEZ 336 d=+2 → ortalamaya hizalanır
        r = RzB(334.0f, +1);
        ck("küçültme → komşunun MERKEZ hattı (dyB=+2, y=336, TURUNCU yuva)",
           r.syB && FEQ(r.dyB, 2.0f) && FEQ(r.gy.pos, 336.0f) && r.gyKind == 1);
        // ham alt 322: hedef ÜST 320 d=-2 → üstüste dizilim (stacking)
        r = RzB(322.0f, -1);
        ck("küçültme → komşunun ÜST hattına bitişik (dyB=-2, çizgi y=320)",
           r.syB && FEQ(r.dyB, -2.0f) && FEQ(r.gy.pos, 320.0f));
        // ham alt 344: üç hat da eşik (6px) dışında → snap YOK
        r = RzB(344.0f, 0);
        ck("uzaktayken snap YOK (tüm hatlar eşik dışı)", !r.syB);
    }
    // BERABERLİK: hedef üst 320 / merkez 328 / alt 336; ham alt 324:
    // üst(-4) ↔ merkez(+4) — yön karar verir (v8.11 ruhu)
    {
        Rect t{ 369.0f, 320.0f, 489.0f, 336.0f };   // 16 px yüksek hedef
        Rect g{ 240.0f, 320.0f, 344.0f, 324.0f };
        ResizeResult down = CalcResize(g, false, false, false, true, &t, 1, FW, FH, 6.0f, 0, +1);
        ResizeResult up   = CalcResize(g, false, false, false, true, &t, 1, FW, FH, 6.0f, 0, -1);
        ck("beraberlikte yön: AŞAĞI → merkez çeker (328), YUKARI → üst kenar (320)",
           FEQ(down.gy.pos, 328.0f) && FEQ(up.gy.pos, 320.0f));
        ResizeResult n = CalcResize(g, false, false, false, true, &t, 1, FW, FH, 6.0f, 0, 0);
        ck("beraberlikte yön yok → karşı kenar > merkez (RKindPrio, üst 320)",
           FEQ(n.gy.pos, 320.0f));
    }
    // SAĞ kenar: yan yana bitişik hizalama — kullanıcının asıl senaryosu
    {
        Rect g{ 240.0f, 320.0f, 367.0f, 344.0f };   // ham sağ 367 (hedef sol 369)
        ResizeResult r = CalcResize(g, false, false, true, false, &btn2, 1, FW, FH, 6.0f, +1, 0);
        ck("sağ kenardan büyütme → komşunun SOL hattına bitişik (dxR=+2, x=369)",
           r.sxR && FEQ(r.dxR, 2.0f) && r.gx.active && FEQ(r.gx.pos, 369.0f));
        g = Rect{ 240.0f, 320.0f, 429.0f, 344.0f };
        r = CalcResize(g, false, false, true, false, &btn2, 1, FW, FH, 6.0f, +1, 0);
        ck("sağ kenar → hedef merkez X (d=0, TURUNCU yuva)",
           r.sxR && FEQ(r.dxR, 0.0f) && FEQ(r.gx.pos, 429.0f) && r.gxKind == 1);
        g = Rect{ 240.0f, 320.0f, 487.0f, 344.0f };
        r = CalcResize(g, false, false, true, false, &btn2, 1, FW, FH, 6.0f, +1, 0);
        ck("sağ kenar → hedef SAĞ hattı (d=+2, x=489)", r.sxR && FEQ(r.dxR, 2.0f));
    }
    // SOL kenar: ham sol 371 → hedef sol 369 d=-2 (sola küçültme)
    {
        Rect g{ 371.0f, 320.0f, 480.0f, 344.0f };
        ResizeResult r = CalcResize(g, true, false, false, false, &btn2, 1, FW, FH, 6.0f, -1, 0);
        ck("sol kenardan küçültme → hedef sol hattı (dxL=-2, x=369)",
           r.sxL && FEQ(r.dxL, -2.0f) && FEQ(r.gx.pos, 369.0f));
    }
    // KÖŞE (BR): iki eksen bağımsız — ham (367, 350) → x:369, y:352
    {
        Rect g{ 240.0f, 320.0f, 367.0f, 350.0f };
        ResizeResult r = CalcResize(g, false, false, true, true, &btn2, 1, FW, FH, 6.0f, +1, +1);
        ck("BR köşe: X→369 VE Y→352 AYNI ANDA (iki eksen bağımsız)",
           r.sxR && FEQ(r.dxR, 2.0f) && r.syB && FEQ(r.dyB, 2.0f));
    }
    // FORM hedefi: alt kenar form altına (600) yapışır
    {
        Rect g{ 240.0f, 500.0f, 344.0f, 598.0f };
        ResizeResult r = CalcResize(g, false, false, false, true, nullptr, 0, FW, FH, 6.0f, 0, +1);
        ck("form alt kenarına yapışma (dyB=+2, çizgi y=600)",
           r.syB && FEQ(r.dyB, 2.0f) && r.gy.active && FEQ(r.gy.pos, 600.0f));
    }
    // TİTREME YOK
    {
        bool same = true;
        ResizeResult first = RzB(350.0f, +1);
        for (int i = 0; i < 20; ++i) {
            ResizeResult r = RzB(350.0f, +1);
            if (!FEQ(r.dyB, first.dyB) || !FEQ(r.gy.pos, first.gy.pos)) same = false;
        }
        ck("aynı girdi 20 çağrı → aynı sonuç (deterministik)", same);
    }
}

// ---------------------------------------------------------------------------
// B) canvas resize akışı — ESKİ davranış (yalnız grid) vs YENİ (v8.13)
// ---------------------------------------------------------------------------
static int GridR(int v) { return (v + 4) / 8 * 8; }

struct RzOut { int x1, y1, x2, y2; };

// YENİ (v8.13) akış — canvas.cpp ApplyHandle ile birebir (tek hedef, tek nesne)
static RzOut FlowR_new(int ox, int oy, int ow, int oh, int dx, int dy, int handle,
                       const snap::Rect& tgt, float formW, float formH, bool gridOn) {
    bool mvL = (handle == 0 || handle == 6 || handle == 7);
    bool mvT = (handle == 0 || handle == 1 || handle == 2);
    bool mvR = (handle == 2 || handle == 3 || handle == 4);
    bool mvB = (handle == 4 || handle == 5 || handle == 6);
    int x1 = ox, y1 = oy, x2 = ox + ow, y2 = oy + oh;
    if (mvL) x1 = ox + dx;
    if (mvT) y1 = oy + dy;
    if (mvR) x2 = ox + ow + dx;
    if (mvB) y2 = oy + oh + dy;
    if (x2 - x1 < 12) { if (mvL) x1 = x2 - 12; else if (mvR) x2 = x1 + 12; }
    if (y2 - y1 < 8)  { if (mvT) y1 = y2 - 8;  else if (mvB) y2 = y1 + 8; }
    snap::Rect g{ (float)x1, (float)y1, (float)x2, (float)y2 };
    int dirX = dx > 0 ? +1 : (dx < 0 ? -1 : 0);
    int dirY = dy > 0 ? +1 : (dy < 0 ? -1 : 0);
    snap::ResizeResult rr = snap::CalcResize(g, mvL, mvT, mvR, mvB, &tgt, 1,
                                             formW, formH, 6.0f, dirX, dirY);
    int ax1 = x1 + (rr.sxL ? (int)(rr.dxL < 0 ? rr.dxL - 0.5f : rr.dxL + 0.5f) : 0);
    int ax2 = x2 + (rr.sxR ? (int)(rr.dxR < 0 ? rr.dxR - 0.5f : rr.dxR + 0.5f) : 0);
    int ay1 = y1 + (rr.syT ? (int)(rr.dyT < 0 ? rr.dyT - 0.5f : rr.dyT + 0.5f) : 0);
    int ay2 = y2 + (rr.syB ? (int)(rr.dyB < 0 ? rr.dyB - 0.5f : rr.dyB + 0.5f) : 0);
    bool snapX = false, snapY = false;
    if (ax2 - ax1 >= 12) { x1 = ax1; x2 = ax2; snapX = (rr.sxL || rr.sxR); }
    if (ay2 - ay1 >= 8)  { y1 = ay1; y2 = ay2; snapY = (rr.syT || rr.syB); }
    if (gridOn && !snapX) { x1 = GridR(x1); x2 = x1 + GridR(x2 - x1); }
    if (gridOn && !snapY) { y1 = GridR(y1); y2 = y1 + GridR(y2 - y1); }
    return { x1, y1, x2, y2 };
}

static void TestFlowResize() {
    printf("== B) Akış: ESKİ (yalnız grid) vs YENİ (v8.13 snap) ==\n");
    // Hedef: 120x32 @ (369,318) → hatları: üst 318 / merkez 334 / alt 350.
    // 104x24 @ (240,320) alt kenarı (344) büyütülüyor, grid AÇIK:
    snap::Rect t{ 369.0f, 318.0f, 489.0f, 350.0f };
    {
        // ESKİ davranış: snap yok — grid(320)+grid(28) = 352 → 350'yi ISKALAR
        int oldBtm = GridR(320) + GridR(348 - 320);
        ck("ESKİ davranış: ham 348 → grid 352 — 350 hattı ISKALANIYOR (kanıt)",
           oldBtm == 352 && oldBtm != 350);
        // YENİ: ham 348 → snap 350 (grid'e uymayan hat YAKALANIR)
        RzOut n = FlowR_new(240, 320, 104, 24, 0, 4, 5, t, 800, 600, true);
        ck("v8.13 grid açık: alt kenar ham 348 → 350'ye YAPIŞIR",
           n.y2 == 350 && n.x2 == 344 && n.x1 == 240);
        // küçültme: ham 334 → merkez 334 (grid'siz durak)
        n = FlowR_new(240, 320, 104, 24, 0, -10, 5, t, 800, 600, true);
        ck("v8.13 grid açık: küçültme ham 334 → MERKEZ 334", n.y2 == 334);
        // snap YOK + grid açık: uzak hedef → 8'lik yuvarlama korunur
        snap::Rect far{ 369.0f, 100.0f, 489.0f, 132.0f };
        RzOut g1 = FlowR_new(240, 320, 104, 24, 0, 40, 5, far, 800, 600, true);
        ck("v8.13 snap YOK: grid yuvarlaması korunur (ham 384 → 384)", g1.y2 == 384);
        // grid KAPALI + snap VAR: ham 348 → 350
        RzOut g2 = FlowR_new(240, 320, 104, 24, 0, 4, 5, t, 800, 600, false);
        ck("v8.13 grid KAPALI: snap yine yakalar (348 → 350)", g2.y2 == 350);
        // sabit kenar ASLA itilmez: üst 320 hep yerinde
        n = FlowR_new(240, 320, 104, 24, 0, 4, 5, t, 800, 600, true);
        ck("sabit (üst) kenar yerinde kalır: y1=320", n.y1 == 320);
    }
}

// ---------------------------------------------------------------------------
// C+D+E) codegen — kaynak işaretleri + üretim kanıtı + guard + derleme
// ---------------------------------------------------------------------------
static void TestCodegen() {
    printf("== C) Kaynak işaretleri — rakip analizin tespitleri ==\n");
    ck("codegen.cpp: ListBox 'return changed' (SelectionChanged artık tetiklenir)",
       HAS("src/codegen.cpp", "return changed;") &&
       HAS("src/codegen.cpp", "SelectionChanged ASLA tetiklenmiyordu"));
    ck("codegen.cpp: Menü cmds döngüsü düzeltildi (empty-continue deseni SİLİNDİ)",
       !HAS("src/codegen.cpp", "if (cmds.empty()) continue;") &&
       HAS("src/codegen.cpp", "cmds += \", \";\n            cmds += UPlain"));
    ck("codegen.cpp: Button Held bağlı (IsItemActive)",
       HAS("src/codegen.cpp", "\"Held\"") && HAS("src/codegen.cpp", "IsItemActive"));
    ck("codegen.cpp: SliderFloat Deactivated bağlı (IsItemDeactivated)",
       HAS("src/codegen.cpp", "\"Deactivated\"") && HAS("src/codegen.cpp", "IsItemDeactivated"));
    ck("codegen.cpp: Hovered bağları (ProgressBar/Panel/ChildWindow/PlotLines)",
       HAS("src/codegen.cpp", "IMOD::ProgressBar ") && HAS("src/codegen.cpp", "\"Hovered\""));
    ck("codegen.cpp: CollapsingHeader/TreeNode Toggled bağlı",
       HAS("src/codegen.cpp", "\"Toggled\"") && HAS("src/codegen.cpp", ".Toggled) "));
    ck("codegen.cpp: TabBar TabChanged bağlı (Selected defter + bayrak temizliği)",
       HAS("src/codegen.cpp", "\"TabChanged\"") && HAS("src/codegen.cpp", "TabChanged = false;"));
    ck("codegen.cpp: Popup Opened/Closed bağlı",
       HAS("src/codegen.cpp", "\"Opened\"") && HAS("src/codegen.cpp", "\"Closed\""));
    ck("codegen.cpp: FontRef Load() üretimde çağrılıyor",
       HAS("src/codegen.cpp", ".Load();   // v8.13: fontu gerçekten yükle"));
    ck("codegen.cpp: runtime FontRef Push/Pop üyeleri",
       HAS("src/codegen.cpp", "bool Push()") && HAS("src/codegen.cpp", "void Pop()"));
    ck("codegen.cpp: RadioButton tıklamada Active=true (WinForms)",
       HAS("src/codegen.cpp", "if (clicked) Active = true;"));
    ck("codegen.cpp: RadioGroup senkron üretimi (EmitRadioGroupSync)",
       HAS("src/codegen.cpp", "EmitRadioGroupSync") &&
       HAS("src/codegen.cpp", "v8.13 RadioGroup"));
    ck("codegen.cpp: ModalPopup Opened/Closed geçiş bayrakları",
       HAS("src/codegen.cpp", "Opened  = (o && !WasOpen);"));
    ck("catalog.cpp: RadioButton Group özelliği (RadioGroup)",
       HAS("src/catalog.cpp", "P(\"Group\",\"string\",\"Davranış\""));
    ck("canvas.cpp: v8.13 boyutlandırma snap akışı (CalcResize çağrısı)",
       HAS("src/canvas.cpp", "snap::CalcResize") && HAS("src/canvas.cpp", "v8.13"));
    ck("canvas.cpp: resize kılavuzları s_rz*'dan kopyalanıyor",
       HAS("src/canvas.cpp", "s_snapGXs = s_rzGXs;"));
    ck("snap.h: v8.13 CalcResize + RKindPrio",
       HAS("src/snap.h", "CalcResize") && HAS("src/snap.h", "RKindPrio"));
    ck("ui_editor.cpp: sizehold selftest komutu",
       HAS("src/ui_editor.cpp", "\"sizehold\""));

    printf("== D) Katalog↔codegen olay guard'ı (rakibin önerisi) ==\n");
    {
        // katalogda görünen HER olay, codegen'de bir bağlama desenine sahip olmalı
        static const struct { const char* ev; const char* marker; } kWired[] = {
            { "Click",            "EmitEventCall(ctx, c, c->name + \".Draw()\", \"Click\")" },
            { "Checked",          "EmitEventCall(ctx, c, c->name + \".Draw()\", \"Checked\")" },
            { "SelectionChanged", "EmitEventCall(ctx, c, c->name + \".Draw()\", \"SelectionChanged\")" },
            { "ColorChanged",     "EmitEventCall(ctx, c, c->name + \".Draw()\", \"ColorChanged\")" },
            { "MenuClick",        "EmitEventCall(ctx, c, c->name + \".Draw()\", \"MenuClick\")" },
            { "Tick",             "HandlerOf(c->name, \"Tick\")" },
            { "ValueChanged",     "\"TextChanged\" : \"ValueChanged\"" },
            { "TextChanged",      "\"TextChanged\" : \"ValueChanged\"" },
            { "EnterPressed",     "\"EnterPressed\"" },
            { "Hovered",          "\"Hovered\"" },
            { "Held",             "\"Held\"" },
            { "Deactivated",      "\"Deactivated\"" },
            { "Toggled",          "\"Toggled\"" },
            { "TabChanged",       "\"TabChanged\"" },
            { "Opened",           "\"Opened\"" },
            { "Closed",           "\"Closed\"" },
        };
        g_catalog.LoadBuiltin();
        std::string cg = SLURP("src/codegen.cpp");
        int missing = 0, checked = 0;
        for (int i = 0; i < (int)(sizeof(kWired) / sizeof(kWired[0])); ++i) {
            bool inCatalog = false;
            for (auto& kv : g_catalog.elements) {
                for (auto& e : kv.second.events)
                    if (e.name == kWired[i].ev) { inCatalog = true; break; }
                if (inCatalog) break;
            }
            if (!inCatalog) continue;
            ++checked;
            if (cg.find(kWired[i].marker) == std::string::npos) {
                printf("    olay '%s' katalogda VAR ama codegen'de bağlanmıyor!\n", kWired[i].ev);
                ++missing;
            }
        }
        ck("katalogdaki tüm olaylar codegen'de bağlanıyor (guard)", missing == 0 && checked >= 12);
    }

    printf("== E) ÜRETİM + derleme kanıtı (tüm yeni bağlar gerçek projede) ==\n");
    {
        std::string tmp = "/tmp/v813gen";
        system(("rm -rf " + tmp).c_str());
        MkDirsA(tmp);
        std::string fakeAppdata = JoinPathA(tmp, "Roaming");
        MkDirsA(fakeAppdata);
        setenv("APPDATA", fakeAppdata.c_str(), 1);
        std::string serr;
        if (sdkint::InstallFromEditor(&serr) <= 0) {
            ck("SDK kurulumu (InstallFromEditor)", false);
            return;
        }
        g_catalog.LoadBuiltin();
        forms::Init();
        // ---- model: her yeni bağın sahibi nesne + olay ATAMASI ----
        auto ev = [](Ctrl* c, const char* name, const char* fn) { c->events[name] = fn; };
        Ctrl* btn = g_model.Add("Button", 40, 40);
        ev(btn, "Held", "btn_Held"); ev(btn, "Hovered", "btn_Hover");
        Ctrl* sf  = g_model.Add("SliderFloat", 40, 100);
        ev(sf, "Deactivated", "sf_Done");
        Ctrl* pb  = g_model.Add("ProgressBar", 40, 150);   ev(pb, "Hovered", "pb_Hover");
        Ctrl* pn  = g_model.Add("Panel", 40, 200);         ev(pn, "Hovered", "pn_Hover");
        Ctrl* cw  = g_model.Add("ChildWindow", 40, 260);   ev(cw, "Hovered", "cw_Hover");
        Ctrl* chh = g_model.Add("CollapsingHeader", 300, 40); ev(chh, "Toggled", "chh_Tog");
        Ctrl* tn  = g_model.Add("TreeNode", 300, 100);     ev(tn, "Toggled", "tn_Tog");
        Ctrl* tb  = g_model.Add("TabBar", 300, 160);       ev(tb, "TabChanged", "tb_Tab");
        Ctrl* pp  = g_model.Add("Popup", 300, 220);
        ev(pp, "Opened", "pp_Open"); ev(pp, "Closed", "pp_Close");
        Ctrl* lb  = g_model.Add("ListBox", 300, 280);      ev(lb, "SelectionChanged", "lb_Sel");
        Ctrl* mn  = g_model.Add("Menu", 300, 340);
        mn->Set("Commands", "Dosya: Aç|Dosya: Çıkış");
        Ctrl* pl  = g_model.Add("PlotLines", 300, 380);    ev(pl, "Hovered", "pl_Hover");
        Ctrl* r1  = g_model.Add("RadioButton", 560, 40);   r1->Set("Group", "Seviye");
        Ctrl* r2  = g_model.Add("RadioButton", 560, 80);   r2->Set("Group", "Seviye");
        Ctrl* fr  = g_model.Add("FontRef", 560, 120);      fr->Set("Text", "DejaVuSans");
        g_model.formW = 800; g_model.formH = 460;
        g_modelDirty = true;

        projmgr::CreateParams p;
        p.name = "V813Ev"; p.folder = tmp; p.vsYear = 2019;
        p.backend = 0; p.themeId = 0; p.openAfter = false;
        std::string err;
        if (!projmgr::CreateProject(p, &err)) {
            ck(("CreateProject: " + err).c_str(), false);
            return;
        }
        std::string st2, er2;
        ck("senkron (tasarım → üretim)", projmgr::SyncActiveProject(&st2, &er2));
        std::string pd = JoinPathA(tmp, "V813Ev");
        std::string f1 = SLURP(JoinPathA(pd, "Form1.cpp"));
        std::string gh = SLURP(JoinPathA(pd, "Global.h"));
        ck("Form1.cpp üretildi", !f1.empty());
        ck("Global.h üretildi", !gh.empty());
        // ---- yeni bağlar üretilen koda DÜŞTÜ mü? ----
        ck("Button Held çağrısı üretildi (IsItemActive → btn_Held)",
           f1.find("if (ImGui::IsItemActive()) btn_Held();") != std::string::npos);
        ck("SliderFloat Deactivated üretildi (IsItemDeactivated → sf_Done)",
           f1.find("if (ImGui::IsItemDeactivated()) sf_Done();") != std::string::npos);
        ck("ProgressBar Hovered üretildi (IsItemHovered → pb_Hover)",
           f1.find("pb_Hover();") != std::string::npos);
        ck("Panel Hovered üretildi (.Hovered → pn_Hover)",
           f1.find(".Hovered) pn_Hover();") != std::string::npos);
        ck("ChildWindow Hovered üretildi (.Hovered → cw_Hover)",
           f1.find(".Hovered) cw_Hover();") != std::string::npos);
        ck("CollapsingHeader Toggled üretildi (.Toggled → chh_Tog)",
           f1.find(".Toggled) chh_Tog();") != std::string::npos);
        ck("TreeNode Toggled üretildi (.Toggled → tn_Tog)",
           f1.find(".Toggled) tn_Tog();") != std::string::npos);
        ck("TabBar TabChanged üretildi (defter + bayrak temizliği + tb_Tab)",
           f1.find(".TabChanged = false; tb_Tab();") != std::string::npos &&
           f1.find("TabChanged = true; }") != std::string::npos &&
           f1.find("Selected = 0;") != std::string::npos);
        ck("Popup Opened/Closed üretildi (.Opened → pp_Open, .Closed → pp_Close)",
           f1.find(".Opened) pp_Open();") != std::string::npos &&
           f1.find(".Closed) pp_Close();") != std::string::npos);
        ck("PlotLines Hovered üretildi (IsItemHovered → pl_Hover)",
           f1.find("pl_Hover();") != std::string::npos);
        ck("ListBox SelectionChanged çağrısı duruyor (if Draw → lb_Sel)",
           f1.find(".Draw()) lb_Sel();") != std::string::npos);
        ck("Menü komutları artık ÜRETİLİYOR (eski döngü hepsini yutuyordu)",
           f1.find("Commands = { u8\"Dosya: Aç\", u8\"Dosya: Çıkış\" };") != std::string::npos);
        ck("FontRef Load() üretildi (form yapıcısında)",
           f1.find(fr->name + ".Load();") != std::string::npos);
        {
            std::string sync1 = "    if (" + r1->name + ".Active) { " + r2->name + ".Active = false; }";
            std::string sync2 = "    if (" + r2->name + ".Active) { " + r1->name + ".Active = false; }";
            ck("RadioGroup senkronu üretildi (birini seçince diğeri kapanır)",
               f1.find(sync1) != std::string::npos && f1.find(sync2) != std::string::npos &&
               f1.find("v8.13 RadioGroup") != std::string::npos);
        }
        ck("Global.h: ListBox düzeltmesi (return changed)",
           gh.find("return changed;") != std::string::npos);
        ck("Global.h: RadioButton tıklamada seçilir",
           gh.find("if (clicked) Active = true;") != std::string::npos);
        ck("Global.h: TabBar Selected/TabChanged üyeleri",
           gh.find("bool TabChanged = false;") != std::string::npos);
        ck("Global.h: ModalPopup Opened/Closed bayrakları",
           gh.find("Opened  = (o && !WasOpen);") != std::string::npos);
        ck("Global.h: FontRef Load/Push/Pop",
           gh.find("void Load() { Resolve(); }") != std::string::npos);

        // ---- gerçek Mingw derlemesi: Global.h + Form1.cpp sözdizimi ----
        const char* MINGW = "/home/z/my-project/tools/__debroot/usr/bin/x86_64-w64-mingw32-g++-posix";
        if (access(MINGW, X_OK) != 0) {
            printf("  [SKIP] Mingw derleyici yok — derleme kanıtı atlandı\n");
        } else {
            std::string imguiDir = "/home/z/my-project/work/god_editor/imgui";
            std::string cmd = std::string(MINGW) + " -std=c++17 -fsyntax-only -I\"" + pd + "\" -I\"" + imguiDir + "\" \"" + JoinPathA(pd, "Global.h") + "\" 2>/tmp/v813_cc1.log";
            bool okGh = (system(cmd.c_str()) == 0);
            ck("Global.h Mingw ile derleniyor (runtime düzeltmeleri geçerli C++)", okGh);
            cmd = std::string(MINGW) + " -std=c++17 -fsyntax-only -I\"" + pd + "\" -I\"" + imguiDir + "\" \"" + JoinPathA(pd, "Form1.cpp") + "\" 2>/tmp/v813_cc2.log";
            bool okF1 = (system(cmd.c_str()) == 0);
            ck("Form1.cpp (tüm olay çağrıları + RadioGroup) Mingw ile derleniyor", okF1);
            if (!okF1) {
                printf("    --- derleyici çıktısı (ilk 25 satır) ---\n");
                system("head -25 /tmp/v813_cc2.log");
            }
        }
    }
}

int main() {
    TestCalcResize();
    TestFlowResize();
    TestCodegen();
    printf("\nSONUC: %d PASS, %d FAIL\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
