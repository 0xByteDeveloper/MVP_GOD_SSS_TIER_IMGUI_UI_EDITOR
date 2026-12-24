// ============================================================================
//  codegen.cpp — ImGui kod üreticisi: editör tasarımı → tam VS2019/MinGW projesi
//  Üretilen uygulama derlenince editördeki form AYNEN ortaya çıkar (WYSIWYG:
//  canvas ve üretim aynı ImGui çağrı dizisini kullanır).
// ============================================================================
#include "codegen.h"
#include <cstring>
#include <cstdio>      // v7.2: remove() — eski klasör-dışı .sln göçü
#include "objstyle.h"
#include "forms.h"
#include "theme.h"
#include "imgod.h"
#include <sstream>
#include <set>
#include <map>       // v8.13: RadioGroup senkronu (grup → radyo listesi)

namespace codegen {

GenSettings g_settings;

std::string HandlerOf(const std::string& obj, const std::string& ev) {
    std::string h = obj;
    for (auto& c : h) if (c == ' ' || c == '-' || c == '.') c = '_';
    return h + "_" + ev;
}

// ---------------------------------------------------------------------------
//  v7.1 — SENKRON: eski <Form>.cpp'den işleyici gövdelerini ayıkla.
//  Biçim (üreticinin kendi yazdığı — kullanıcı gövdeyi doldurur):
//      void Form1::button1_Click() {
//          ...kullanıcı kodu...
//      }
//  Render() İSTİSNADIR (editör bloğu — daima yeniden üretilir).
// ---------------------------------------------------------------------------
void ExtractPrevCode(const std::string& formCppText, PrevCode& out) {
    out.handlerBodies.clear();
    out.onLoadBody.clear();
    out.loaded = true;
    std::istringstream in(formCppText);
    std::string line, key, buf;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();   // VS CRLF dayanımı
        if (key.empty()) {
            // başlangıç: "void <Sınıf>::<işlev>() {" (tek satır imza)
            if (line.rfind("void ", 0) == 0) {
                size_t cc = line.find("::");
                size_t pa = line.find('(');
                if (cc != std::string::npos && pa != std::string::npos && cc < pa) {
                    std::string fn = line.substr(cc + 2, pa - cc - 2);
                    std::string rest = line.substr(pa);
                    // "Render" ve "Reset" editörün SAHİPLİĞİNDEDIR (tasarım üretimi) —
                    // eski gövde korunmaz, her üretimde yenisi yazılır (v7.4: Reset
                    // yetim işleyici sanılıp İKİNCİ KEZ üretiliyordu → çift tanım)
                    if (!fn.empty() && fn != "Render" && fn != "Reset" && fn.find(' ') == std::string::npos &&
                        rest.find(") {") != std::string::npos) {
                        key = (fn == "OnLoad") ? "\x01" : fn;
                        buf = line + "\n";
                    }
                }
            }
        } else {
            buf += line + "\n";
            if (line == "}") {          // sütun-0 kapanış = işlev bitti
                if (key == "\x01") out.onLoadBody = buf;
                else out.handlerBodies[key] = buf;
                key.clear(); buf.clear();
            }
        }
    }
}

// <Form>.cpp metninde "void <Form>::<handler>()" satırı (1 tabanlı; 0 = yok)
int FindHandlerLine(const std::string& formCppText, const std::string& formName,
                    const std::string& handler) {
    std::string sig = "void " + formName + "::" + handler + "()";
    std::istringstream in(formCppText);
    std::string line;
    int n = 0;
    while (std::getline(in, line)) {
        n++;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind(sig, 0) == 0) return n;
    }
    return 0;
}

// içerik farklıysa yaz — aynıysa dosyaya DOKUNMA (zaman damgası korunur,
// VS açık belge için "yeniden yüklensin mi" sormaz)
bool WriteFileIfDifferent(const std::string& path, const std::string& data) {
    std::string old;
    if (ReadFileTextA(path, old) && old == data) return true;
    return WriteFileTextA(path, data);
}

// ---------------------------------------------------------------------------
//  yardımcılar
static std::string NumOf(const Ctrl* c, const char* k, const char* def) {
    auto it = c->props.find(k);
    if (it == c->props.end()) return def;
    return it->second.empty() ? std::string(def) : TrimA(it->second);
}
static std::string StrOf(const Ctrl* c, const char* k, const char* def) {
    auto it = c->props.find(k);
    return it == c->props.end() ? std::string(def) : it->second;
}
static std::string FNum(double d) {
    char b[64]; snprintf(b, sizeof b, "%.6g", d);
    std::string s = b;
    // C++ standardı: 40f GEÇERSİZ — kayan nokta sabiti '.' ya da üs İSTER.
    // Bu yüzden daima ondalık nokta garanti et: 40 → 40.0f
    if (s.find('.') == std::string::npos && s.find('e') == std::string::npos &&
        s.find("inf") == std::string::npos && s.find("nan") == std::string::npos)
        s += ".0";
    if (s.find("inf") == std::string::npos && s.find("nan") == std::string::npos) s += "f";
    return s;
}
static std::string FNumS(const std::string& v, double def) {
    if (v.empty()) return FNum(def);
    char* e = nullptr; double d = strtod(v.c_str(), &e);
    if (e == v.c_str()) return FNum(def);
    return FNum(d);
}
static std::string INum(const std::string& v, long def) {
    if (v.empty()) return std::to_string(def);
    char* e = nullptr; long d = strtol(v.c_str(), &e, 10);
    if (e == v.c_str()) return std::to_string(def);
    return std::to_string(d);
}
static std::string Vec2Arg(int w, int h) {
    if (w > 0 || h > 0) return "ImVec2(" + std::to_string(w) + ", " + std::to_string(h) + ")";
    return "ImVec2(0, 0)";
}
static std::string FormFlagsOf(const Model& m) {
    // formProps["Flags"]: "NoTitleBar|NoResize|NoCollapse|AlwaysAutoResize" (| ile)
    std::string f = "0";
    auto it = m.formProps.find("Flags");
    if (it == m.formProps.end()) return f;
    for (auto& s : SplitW(Utf8ToWideStr(it->second), L'|')) {
        std::string t = TrimA(WideStrToUtf8(s));
        if (t == "NoTitleBar") f += " | ImGuiWindowFlags_NoTitleBar";
        else if (t == "NoResize") f += " | ImGuiWindowFlags_NoResize";
        else if (t == "NoCollapse") f += " | ImGuiWindowFlags_NoCollapse";
        else if (t == "NoMove") f += " | ImGuiWindowFlags_NoMove";
        else if (t == "AlwaysAutoResize") f += " | ImGuiWindowFlags_AlwaysAutoResize";
        else if (t == "NoScrollbar") f += " | ImGuiWindowFlags_NoScrollbar";
        else if (t == "MenuBar") f += " | ImGuiWindowFlags_MenuBar";
    }
    return f;
}

// ---------------------------------------------------------------------------
//  nesne → C++ satır(lar)ı üretimi (canvas ile BİREBİR aynı çağrı dizisi)
struct EmitCtx {
    std::ostringstream body;      // Render() gövdesi
    std::ostringstream decls;     // sınıf içindeki nesne bildirimleri
    std::ostringstream handlers; // handler prototipleri + boş gövdeler
    std::ostringstream initlist; // yapıcı içindeki ek bağlamalar
    std::ostringstream resets;   // v7.4: Reset() gövdesi — CloseForm tasarım durumuna döndürür
    const Model* m = nullptr;     // çocuk taraması için emit edilen model
};

static void EmitEventCall(EmitCtx& ctx, const Ctrl* c, const std::string& cond, const std::string& ev) {
    auto it = c->events.find(ev);
    std::string h = it != c->events.end() && !it->second.empty() ? it->second : HandlerOf(c->name, ev);
    ctx.body << "    if (" << cond << ") " << h << "();\n";
}

// v8.13 — RadioGroup senkronu (rakip analizin tespiti + WinForms davranışı):
// "Group" özelliği AYNI olan RadioButton'lardan işaretli olan, aynı gruptaki
// diğerlerinin işaretini HER KAREDE kaldırır — grupta yalnız BİRİ seçili
// kalır. Form Render() gövdesinin SONUNA (tüm kontrollerden sonra) yazılır;
// radyo tıklamada kendini işaretler (IMOD::RadioButton v8.13), bu blok da
// aynı gruptakileri kapatır. Boş Group = bağımsız radyo (senkron yok).
static void EmitRadioGroupSync(EmitCtx& ctx, const Model& m) {
    std::map<std::string, std::vector<std::string>> groups;
    for (Ctrl* c : m.ctrls) {
        if (c->type != "RadioButton") continue;
        std::string g = StrOf(c, "Group", "");
        if (g.empty()) continue;
        groups[g].push_back(c->name);
    }
    for (auto& kv : groups) {
        if (kv.second.size() < 2) continue;   // tek başına grup — senkron gereksiz
        ctx.body << "    // v8.13 RadioGroup \"" << kv.first << "\": biri seçilince aynı gruptakiler kapanır\n";
        for (size_t i = 0; i < kv.second.size(); ++i) {
            ctx.body << "    if (" << kv.second[i] << ".Active) { ";
            for (size_t j = 0; j < kv.second.size(); ++j)
                if (j != i) ctx.body << kv.second[j] << ".Active = false; ";
            ctx.body << "}\n";
        }
    }
}

// tasarım özelliği → initlist bağlama satırı (WinForms InitializeComponent ruhu:
// değerler FORM YAPICISINDA bir kez bağlanır, kullanıcı kodu runtime'da serbestçe değiştirir)
// v7.4: aynı satır Reset() gövdesine de gider — CloseForm formu YENİDEN DOĞURUR:
// TextBox'a kullanıcı yazdığı yazı, CheckBox durumu... TASARIM değerine döner.
static void Bind(EmitCtx& ctx, const Ctrl* c, const std::string& line) {
    ctx.initlist << "    " << c->name << "." << line << ";\n";
    ctx.resets  << "    " << c->name << "." << line << ";\n";
}
// "Seçenek##checkbox1" biçimli benzersiz etiket (görünen metin + ID soneki)
// 6. TUR: "Etiketleri Gizle" ayarı açıkken yan-metinli tipler yalnız "##ad"
// yazar — üretilen uygulama da editördeki gibi ETİKETSİZ görünür (WYSIWYG).
static std::string ULabel(const Ctrl* c, const char* textProp, const char* defText) {
    std::string t = StrOf(c, textProp, defText);
    if (g_hideLabels && HasAdjacentLabel(c->type)) t.clear();
    return "u8\"" + EscCppUtf8(t) + "##" + c->name + "\"";
}
static std::string UPlain(const std::string& s) {   // düz u8 sabiti
    return "u8\"" + EscCppUtf8(s) + "\"";
}
static std::string FVec2(int w, int h) {
    return "ImVec2(" + std::to_string(w) + ", " + std::to_string(h) + ")";
}
static std::string FVec4(float r, float g, float b, float a) {
    return "ImVec4(" + FNum(r) + "f, " + FNum(g) + "f, " + FNum(b) + "f, " + FNum(a) + "f)";
}

static void EmitCtrl(EmitCtx& ctx, const Ctrl* c) {
    const Model& m = *ctx.m;
    const std::string& t = c->type;
    const std::string pos = "ImVec2(" + std::to_string(c->x) + ", " + std::to_string(c->y) + ")";
    // stil/renk geçersiz kılmaları — canvas ile AYNI push dizisi (WYSIWYG)
    const std::string stPush = objstyle::EmitPush(c);
    const std::string stPop  = objstyle::EmitPop(objstyle::CountPushes(c));
    const bool disabled = c->GetB("Disabled");
    if (!stPush.empty()) ctx.body << stPush;
    if (disabled) ctx.body << "    ImGui::BeginDisabled();\n";

    if (t == "Button") {
        int w = (int)strtol(NumOf(c, "SizeArgW", "120").c_str(), nullptr, 10);
        int h = (int)strtol(NumOf(c, "SizeArgH", "28").c_str(), nullptr, 10);
        std::string size = (c->w > 0 || c->h > 0) ? Vec2Arg(c->w, c->h) : Vec2Arg(w, h);
        if (c->GetB("Repeat")) ctx.body << "    ImGui::PushButtonRepeat(true);\n";
        ctx.body << "    ImGui::SetCursorPos(" << pos << ");\n";
        if (c->GetB("Small"))
            EmitEventCall(ctx, c, "ImGui::SmallButton(" + std::string(ULabel(c, "Text", "Buton")) + ")", "Click");
        else
            EmitEventCall(ctx, c, "ImGui::Button(" + std::string(ULabel(c, "Text", "Buton")) + ", " + size + ")", "Click");
        // v8.13: EmitEventCall — kullanıcı Events panelinde özel işleyici adı
        // girdiyse (ör. btnKaydet_OnOk) ÇAĞRI da o adı kullanır; HandlerOf
        // varsayılanı yalnız boşken. (Eski kod özel adı yoksayıyordu → prototip
        // lb_Sel ama çağrı listBox1_SelectionChanged → üretilen proje DERLENMİYORDU.)
        if (c->GetB("Repeat")) ctx.body << "    ImGui::PopButtonRepeat();\n";
        auto it = c->events.find("Hovered");
        if (it != c->events.end() && !it->second.empty())
            ctx.body << "    if (ImGui::IsItemHovered()) " << it->second << "();\n";
        if (!StrOf(c, "Tooltip", "").empty())
            ctx.body << "    if (ImGui::IsItemHovered()) ImGui::SetTooltip(\"%s\", " << UPlain(StrOf(c, "Tooltip", "")) << ");\n";
        // v8.13 — "Held" (basılı tutulunca): katalogda tanımlıydı, üretilen
        // uygulamada HİÇ çağrılmıyordu (rakip analizin tespiti — artık bağlı)
        {
            auto itH = c->events.find("Held");
            if (itH != c->events.end() && !itH->second.empty())
                ctx.body << "    if (ImGui::IsItemActive()) " << itH->second << "();   // v8.13 Held\n";
        }
        ctx.decls << "    // " << c->name << " : Button — tasarım: " << StrOf(c, "Text", "") << "\n";
    }
    else if (t == "Checkbox") {
        Bind(ctx, c, "Text = " + ULabel(c, "Text", "Seçenek"));
        // BOYUT (WYSIWYG): genişlik/yükseklik — canvas ile aynı dönüşüm
        // (FramePadding ölçekleme + etiket kısaltma) IMOD::Checkbox içinde.
        Bind(ctx, c, "Width = " + std::to_string(c->w > 0 ? c->w : 0));
        Bind(ctx, c, "Height = " + std::to_string(c->h > 0 ? c->h : 0));
        ctx.body << "    ImGui::SetCursorPos(" << pos << ");\n";
        ctx.body << "    " << c->name << ".Checked0 = " << (c->GetB("Checked") ? "true" : "false") << ";\n";
        EmitEventCall(ctx, c, c->name + ".Draw()", "Checked");   // v8.13: özel ad saygısı
        ctx.decls << "    IMOD::Checkbox " << c->name << ";   // tasarım: " << StrOf(c, "Text", "") << "\n";
        ctx.resets << "    " << c->name << ".Checked = " << (c->GetB("Checked") ? "true" : "false") << ";   // tasarım değeri\n";
    }
    else if (t == "RadioButton") {
        Bind(ctx, c, "Text = " + ULabel(c, "Text", "Seçim"));
        Bind(ctx, c, std::string("Active = ") + (c->GetB("Active") ? "true" : "false"));
        Bind(ctx, c, "Width = " + std::to_string(c->w > 0 ? c->w : 0));
        Bind(ctx, c, "Height = " + std::to_string(c->h > 0 ? c->h : 0));
        ctx.body << "    ImGui::SetCursorPos(" << pos << ");\n";
        EmitEventCall(ctx, c, c->name + ".Draw()", "Click");   // v8.13: özel ad saygısı
        ctx.decls << "    IMOD::RadioButton " << c->name << ";\n";
    }
    else if (t == "SliderFloat" || t == "SliderInt" || t == "DragFloat" || t == "DragInt" ||
             t == "InputText" || t == "InputTextMultiline" || t == "TextBox" || t == "TextBoxMultiline" ||
             t == "InputInt" || t == "InputFloat") {
        Bind(ctx, c, "Text = " + ULabel(c, "Text", t == "InputText" || t == "InputTextMultiline" || t == "TextBox" || t == "TextBoxMultiline" ? "Yazı" : "Değer"));
        if (t == "SliderFloat" || t == "DragFloat" || t == "InputFloat") {
            Bind(ctx, c, "Value = " + FNum((float)atof(NumOf(c, "Value", "0").c_str())));
            Bind(ctx, c, "Min = " + FNum((float)atof(NumOf(c, "Min", "0").c_str())));
            Bind(ctx, c, "Max = " + FNum((float)atof(NumOf(c, "Max", "100").c_str())));
        } else if (t == "SliderInt" || t == "DragInt" || t == "InputInt") {
            Bind(ctx, c, "Value = " + std::to_string((int)strtol(NumOf(c, "Value", "0").c_str(), nullptr, 10)));
            Bind(ctx, c, "Min = " + std::to_string((int)strtol(NumOf(c, "Min", "0").c_str(), nullptr, 10)));
            Bind(ctx, c, "Max = " + std::to_string((int)strtol(NumOf(c, "Max", "100").c_str(), nullptr, 10)));
        }
        if (t == "SliderFloat" || t == "SliderInt") Bind(ctx, c, "Format = " + UPlain(StrOf(c, "Format", t == "SliderFloat" ? "%.1f" : "%d")));
        if (t == "DragFloat" || t == "DragInt")    Bind(ctx, c, "Speed = " + FNum((float)atof(NumOf(c, "Speed", "1").c_str())));
        if (t == "InputInt" || t == "InputFloat")   Bind(ctx, c, "Step = " + FNum((float)atof(NumOf(c, "Step", "1").c_str())));
        if (t == "InputText" || t == "TextBox") {
            Bind(ctx, c, "Value = " + UPlain(StrOf(c, "Value", "")));
            Bind(ctx, c, "Hint = " + UPlain(StrOf(c, "Hint", "")));
            Bind(ctx, c, std::string("Password = ") + (c->GetB("Password") ? "true" : "false"));
            Bind(ctx, c, std::string("ReadOnly = ") + (c->GetB("ReadOnly") ? "true" : "false"));
        }
        if (t == "InputTextMultiline" || t == "TextBoxMultiline") {
            Bind(ctx, c, "Value = " + UPlain(StrOf(c, "Value", "")));
            Bind(ctx, c, "ReadOnly = " + std::string(c->GetB("ReadOnly") ? "true" : "false"));
            Bind(ctx, c, "Size = " + FVec2(c->w ? c->w : (int)strtol(NumOf(c, "Width", "280").c_str(), nullptr, 10),
                                            c->h ? c->h : (int)strtol(NumOf(c, "Height", "120").c_str(), nullptr, 10)));
        }
        // BOYUT (WYSIWYG): genişlik tasarım değerinden — canvas SetNextItemWidth ile
        // AYNI değeri uygular; derlenen uygulama da birebir aynı genişlikte çizilir.
        // (Multiline hariç — onun Size(w,h) zaten bağlı)
        if (t != "InputTextMultiline" && t != "TextBoxMultiline")
            Bind(ctx, c, "Width = " + std::to_string(c->w > 0 ? c->w : 0));
        // 6. TUR: çerçeve ailesi — YÜKSEKLİK de tasarım değerinden (canvas ↔ IMOD
        // aynı FramePadding ölçeklemesi; "yukarı aşağı büyütüp küçültme" artık mümkün)
        if (t != "InputTextMultiline" && t != "TextBoxMultiline")
            Bind(ctx, c, "Height = " + std::to_string(c->h > 0 ? c->h : 0));
        std::string defEv = (t == "InputText" || t == "InputTextMultiline" || t == "TextBox" || t == "TextBoxMultiline") ? "TextChanged" : "ValueChanged";
        ctx.body << "    ImGui::SetCursorPos(" << pos << ");\n";
        EmitEventCall(ctx, c, c->name + ".Draw()", defEv);   // v8.13: özel ad saygısı
        // v8.13 — "Deactivated" (kaydırma bitince): SliderFloat katalogda
        // tanımlıydı, çağrılmıyordu (rakip analizin tespiti). SliderInt/Drag*/Input*
        // kataloğunda bu olay YOK — yalnız SliderFloat'ta üretilir.
        if (t == "SliderFloat") {
            auto itD = c->events.find("Deactivated");
            if (itD != c->events.end() && !itD->second.empty())
                ctx.body << "    if (ImGui::IsItemDeactivated()) " << itD->second << "();   // v8.13 Deactivated\n";
        }
        // TextBox = ImGui::InputText sarmalayıcısı (IMOD::InputText) — ad M2God sözlüğü
        ctx.decls << "    IMOD::" << (t == "TextBox" ? "InputText" : (t == "TextBoxMultiline" ? "InputTextMultiline" : t)) << " " << c->name << ";   // tasarım: " << StrOf(c, "Text", "") << "\n";
        // v7.4: metin kutuları Buffer'ı Value'dan doldurur — Reset'te buffer da
        // tazelensin ki CloseForm sonrası ESKİ yazı ekranda kalmasın
        if (t == "InputText" || t == "InputTextMultiline" || t == "TextBox" || t == "TextBoxMultiline")
            ctx.resets << "    " << c->name << ".InitBuf = false;   // buffer yeniden dolar (Value'dan)\n";
        if (t == "InputText" || t == "TextBox") {
            auto it = c->events.find("EnterPressed");
            if (it != c->events.end() && !it->second.empty())
                ctx.body << "    if (" << c->name << ".EnterPressed) " << it->second << "();\n";
        }
    }
    else if (t == "Combo" || t == "ListBox") {
        Bind(ctx, c, "Text = " + ULabel(c, "Text", t == "Combo" ? "Seçim" : "Liste"));
        std::string items;
        for (auto& s : SplitW(Utf8ToWideStr(StrOf(c, "Items", "")), L'|')) {
            if (!items.empty()) items += ", ";
            items += UPlain(WideStrToUtf8(s));
        }
        Bind(ctx, c, "Items = { " + items + " }");
        Bind(ctx, c, "Selected = " + std::to_string((int)strtol(NumOf(c, "Selected", "0").c_str(), nullptr, 10)));
        if (t == "ListBox")
            Bind(ctx, c, "HeightItems = " + std::to_string((int)strtol(NumOf(c, "HeightItems", "5").c_str(), nullptr, 10)));
        // BOYUT (WYSIWYG): Combo genişliği SetNextItemWidth ile; ListBox TAM boyutu
        // (w,h) BeginListBox'a — canvas'la birebir aynı değerler.
        if (t == "Combo") {
            Bind(ctx, c, "Width = " + std::to_string(c->w > 0 ? c->w : 0));
            // 6. TUR: yükseklik de tasarım değerinden (FramePadding ölçekleme)
            Bind(ctx, c, "Height = " + std::to_string(c->h > 0 ? c->h : 0));
        }
        if (t == "ListBox")
            Bind(ctx, c, "Size = " + Vec2Arg(c->w, c->h));
        ctx.body << "    ImGui::SetCursorPos(" << pos << ");\n";
        EmitEventCall(ctx, c, c->name + ".Draw()", "SelectionChanged");   // v8.13: özel ad saygısı
        ctx.decls << "    IMOD::" << t << " " << c->name << ";\n";
    }
    else if (t == "ColorEdit4") {
        Bind(ctx, c, "Text = " + ULabel(c, "Text", "Renk"));
        Bind(ctx, c, "Col = " + FVec4((float)atof(NumOf(c, "R", "255").c_str()) / 255.0f,
                                       (float)atof(NumOf(c, "G", "255").c_str()) / 255.0f,
                                       (float)atof(NumOf(c, "B", "255").c_str()) / 255.0f,
                                       (float)atof(NumOf(c, "A", "255").c_str()) / 255.0f));
        Bind(ctx, c, "Width = " + std::to_string(c->w > 0 ? c->w : 0));   // WYSIWYG genişlik
        Bind(ctx, c, std::string("NoInputs = ") + (c->GetB("AlphaPreview") ? "false" : "true"));   // canvas kipiyle aynı
        ctx.body << "    ImGui::SetCursorPos(" << pos << ");\n";
        EmitEventCall(ctx, c, c->name + ".Draw()", "ColorChanged");   // v8.13: özel ad saygısı
        ctx.decls << "    IMOD::ColorEdit4 " << c->name << ";\n";
    }
    else if (t == "ProgressBar") {
        Bind(ctx, c, "Value = " + FNum((float)atof(NumOf(c, "Value", "0.5").c_str())));
        Bind(ctx, c, "Overlay = " + UPlain(StrOf(c, "Overlay", "")));
        Bind(ctx, c, "Size = " + FVec2(c->w ? c->w : (int)strtol(NumOf(c, "Width", "200").c_str(), nullptr, 10),
                                        c->h ? c->h : (int)strtol(NumOf(c, "Height", "18").c_str(), nullptr, 10)));
        ctx.body << "    ImGui::SetCursorPos(" << pos << ");\n";
        ctx.body << "    " << c->name << ".Draw();\n";
        // v8.13 — "Hovered": ProgressBar katalogda tanımlıydı, çağrılmıyordu
        {
            auto itH = c->events.find("Hovered");
            if (itH != c->events.end() && !itH->second.empty())
                ctx.body << "    if (ImGui::IsItemHovered()) " << itH->second << "();   // v8.13 Hovered\n";
        }
        ctx.decls << "    IMOD::ProgressBar " << c->name << ";\n";
    }
    else if (t == "Separator") {
        // BOYUT UYGULA (W+H): gerçek ayraç — W×H dolgu çubuğu (IMOD::Separator).
        // Canvas AYNI çubuğu AddRectFilled ile çizer (WYSIWYG).
        Bind(ctx, c, "Size = " + FVec2(c->w ? c->w : (int)strtol(NumOf(c, "Width", "200").c_str(), nullptr, 10),
                                        c->h ? c->h : (int)strtol(NumOf(c, "Height", "2").c_str(), nullptr, 10)));
        ctx.body << "    ImGui::SetCursorPos(" << pos << ");\n";
        ctx.body << "    " << c->name << ".Draw();\n";
        ctx.decls << "    IMOD::Separator " << c->name << ";\n";
    }
    else if (t == "SeparatorText") {
        // BOYUT UYGULA (W): çizgi w'ye kadar — IMOD::SeparatorText child-clip sarması.
        Bind(ctx, c, "Text = " + ULabel(c, "Text", "Bölüm"));
        Bind(ctx, c, "Width = " + std::to_string(c->w > 0 ? c->w : 0));
        ctx.body << "    ImGui::SetCursorPos(" << pos << ");\n";
        ctx.body << "    " << c->name << ".Draw();\n";
        ctx.decls << "    IMOD::SeparatorText " << c->name << ";\n";
    }
    else if (t == "Text" || t == "TextColored" || t == "BulletText" || t == "LabelText") {
        // kimliksiz çıktılar — ## soneki GÖRÜNÜR, bu yüzden düz metin (çakışma yok)
        std::string s = EscCppUtf8(StrOf(c, "Text", "Etiket"));
        ctx.body << "    ImGui::SetCursorPos(" << pos << ");\n";
        if (t == "Text") {
            // BOYUT UYGULA (W): PushTextWrapPos — metin w'de kayar (canvas aynı).
            if (c->w > 0) {
                ctx.body << "    ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + " << FNum((double)c->w) << ");\n";
            }
            // v7: metin '%' içerebilir (%APPDATA% gibi) → daima "%s" ile yaz
            // (ImGui::Text biçim dizisi bekler — düz geçirmek bozuk çıktı yapar)
            if (c->GetB("Wrapped") && c->w <= 0) ctx.body << "    ImGui::TextWrapped(\"%s\", " << UPlain(StrOf(c, "Text", "Etiket")) << ");\n";
            else ctx.body << "    ImGui::Text(\"%s\", " << UPlain(StrOf(c, "Text", "Etiket")) << ");\n";
            if (c->w > 0) ctx.body << "    ImGui::PopTextWrapPos();\n";
        }
        else if (t == "TextColored") {
            int r = (int)strtol(NumOf(c, "R", "255").c_str(), nullptr, 10);
            int g = (int)strtol(NumOf(c, "G", "200").c_str(), nullptr, 10);
            int b = (int)strtol(NumOf(c, "B", "80").c_str(), nullptr, 10);
            if (c->w > 0) {
                ctx.body << "    ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + " << FNum((double)c->w) << ");\n";
            }
            ctx.body << "    ImGui::TextColored(" << FVec4(r/255.0f, g/255.0f, b/255.0f, 1.0f) << ", \"%s\", " << UPlain(StrOf(c, "Text", "Renkli etiket")) << ");\n";
            if (c->w > 0) ctx.body << "    ImGui::PopTextWrapPos();\n";
        }
        else if (t == "BulletText") {
            // BOYUT UYGULA (W): kaydırma yok → etiket w'ye sığdırılır (IMOD aynı).
            Bind(ctx, c, "Text = " + UPlain(StrOf(c, "Text", "Madde")));
            Bind(ctx, c, "Width = " + std::to_string(c->w > 0 ? c->w : 0));
            ctx.body << "    " << c->name << ".Draw();\n";
            ctx.decls << "    IMOD::BulletText " << c->name << ";\n";
        }
        else {
            // LabelText — BOYUT UYGULA (W): değer öğe genişliğinin sağ ucunda
            // hizalanır (CalcItemWidth). Canvas aynı SetNextItemWidth'ı uygular.
            if (c->w > 0)
                ctx.body << "    ImGui::SetNextItemWidth(" << FNum((double)c->w) << ");\n";
            ctx.body << "    ImGui::LabelText(" << ULabel(c, "Text", "Alan") << ", \"%s\", " << UPlain(StrOf(c, "Value", "değer")) << ");\n";
        }
    }
    else if (t == "PlotLines" || t == "PlotHistogram") {
        Bind(ctx, c, "Text = " + ULabel(c, "Text", t == "PlotLines" ? "Grafik" : "Histogram"));
        std::string data;
        for (auto& s : SplitW(Utf8ToWideStr(StrOf(c, "Items", "")), L'|')) {
            if (!data.empty()) data += ", ";
            data += FNum((float)wcstod(s.c_str(), nullptr));
        }
        if (data.empty()) data = "0.0f";
        Bind(ctx, c, "Data = { " + data + " }");
        if (t == "PlotLines") {
            Bind(ctx, c, "ScaleMin = " + FNum((float)atof(NumOf(c, "ScaleMin", "0").c_str())));
            Bind(ctx, c, "ScaleMax = " + FNum((float)atof(NumOf(c, "ScaleMax", "1").c_str())));
        }
        Bind(ctx, c, "Size = " + FVec2(c->w ? c->w : (int)strtol(NumOf(c, "Width", "280").c_str(), nullptr, 10),
                                        c->h ? c->h : (int)strtol(NumOf(c, "Height", "120").c_str(), nullptr, 10)));
        ctx.body << "    ImGui::SetCursorPos(" << pos << ");\n";
        ctx.body << "    " << c->name << ".Draw();\n";
        // v8.13 — "Hovered": PlotLines katalogda tanımlıydı, çağrılmıyordu
        // (PlotHistogram kataloğunda bu olay yoktur — yalnız PlotLines)
        if (t == "PlotLines") {
            auto itH = c->events.find("Hovered");
            if (itH != c->events.end() && !itH->second.empty())
                ctx.body << "    if (ImGui::IsItemHovered()) " << itH->second << "();   // v8.13 Hovered\n";
        }
        ctx.decls << "    IMOD::" << t << " " << c->name << ";\n";
    }
    else if (t == "Panel") {
        // PANEL — WinForms Panel: kenarlıklı child bölge (ImGui::BeginChild).
        // Nesneler İÇİNE yerleştirilebilir; editör canvas'ı aynı çizimi kullanır.
        Bind(ctx, c, "Text = " + ULabel(c, "Text", "Panel"));   // ## sonekli benzersiz child kimliği
        Bind(ctx, c, "Size = " + FVec2(c->w ? c->w : (int)strtol(NumOf(c, "Width", "300").c_str(), nullptr, 10),
                                        c->h ? c->h : (int)strtol(NumOf(c, "Height", "200").c_str(), nullptr, 10)));
        Bind(ctx, c, std::string("Border = ") + (c->GetB("Border") ? "true" : "false"));
        Bind(ctx, c, "Rounding = " + FNumS(NumOf(c, "Rounding", "-1"), -1.0));
        ctx.body << "    ImGui::SetCursorPos(" << pos << ");\n";
        ctx.body << "    " << c->name << ".Begin();\n";
        for (Ctrl* ch : m.ChildrenOf(const_cast<Ctrl*>(c))) EmitCtrl(ctx, ch);
        ctx.body << "    " << c->name << ".End();\n";
        // v8.13 — "Hovered": Panel katalogda tanımlıydı, çağrılmıyordu. Panel
        // BEGIN içinde IsWindowHovered ile ölçülür (End sonrası son öğe
        // artık panelin kendisi DEĞİLDIR — güvenli olan üye üzerinden okumak)
        {
            auto itH = c->events.find("Hovered");
            if (itH != c->events.end() && !itH->second.empty())
                ctx.body << "    if (" << c->name << ".Hovered) " << itH->second << "();   // v8.13 Hovered\n";
        }
        ctx.decls << "    IMOD::Panel " << c->name << ";\n";
    }
    else if (t == "ChildWindow") {
        Bind(ctx, c, "Text = " + ULabel(c, "Text", "Child"));   // ## sonekli: child kimliği benzersiz
        Bind(ctx, c, "Size = " + FVec2(c->w ? c->w : (int)strtol(NumOf(c, "Width", "300").c_str(), nullptr, 10),
                                        c->h ? c->h : (int)strtol(NumOf(c, "Height", "200").c_str(), nullptr, 10)));
        Bind(ctx, c, std::string("Border = ") + (c->GetB("Border") ? "true" : "false"));
        ctx.body << "    ImGui::SetCursorPos(" << pos << ");\n";
        ctx.body << "    " << c->name << ".Begin();\n";
        for (Ctrl* ch : m.ChildrenOf(const_cast<Ctrl*>(c))) EmitCtrl(ctx, ch);
        ctx.body << "    " << c->name << ".End();\n";
        // v8.13 — "Hovered": ChildWindow katalogda tanımlıydı, çağrılmıyordu
        {
            auto itH = c->events.find("Hovered");
            if (itH != c->events.end() && !itH->second.empty())
                ctx.body << "    if (" << c->name << ".Hovered) " << itH->second << "();   // v8.13 Hovered\n";
        }
        ctx.decls << "    IMOD::ChildWindow " << c->name << ";\n";
    }
    else if (t == "GroupBox") {
        Bind(ctx, c, "Text = " + UPlain(StrOf(c, "Text", "Grup")));   // görünür başlık
        Bind(ctx, c, "Id = " + UPlain(c->name));                        // benzersiz child kimliği
        Bind(ctx, c, "Size = " + FVec2(c->w ? c->w : (int)strtol(NumOf(c, "Width", "320").c_str(), nullptr, 10),
                                        c->h ? c->h : (int)strtol(NumOf(c, "Height", "160").c_str(), nullptr, 10)));
        ctx.body << "    ImGui::SetCursorPos(" << pos << ");\n";
        ctx.body << "    " << c->name << ".Begin();\n";
        for (Ctrl* ch : m.ChildrenOf(const_cast<Ctrl*>(c))) EmitCtrl(ctx, ch);
        ctx.body << "    " << c->name << ".End();\n";
        ctx.decls << "    IMOD::GroupBox " << c->name << ";\n";
    }
    else if (t == "CollapsingHeader" || t == "TreeNode") {
        Bind(ctx, c, "Text = " + ULabel(c, "Text", t == "CollapsingHeader" ? "Başlık" : "Düğüm"));
        Bind(ctx, c, std::string("DefaultOpen = ") + (c->GetB("DefaultOpen") ? "true" : "false"));
        // BOYUT UYGULA (W): başlık w'lik child bölgeye sınırlanır (IMOD aynı).
        Bind(ctx, c, "Width = " + std::to_string(c->w > 0 ? c->w : 0));
        ctx.body << "    ImGui::SetCursorPos(" << pos << ");\n";
        ctx.body << "    if (" << c->name << ".Begin()) {\n";
        for (Ctrl* ch : m.ChildrenOf(const_cast<Ctrl*>(c))) EmitCtrl(ctx, ch);
        ctx.body << "    }\n";
        // v8.13 — "Toggled" (aç/kapa değişince): CollapsingHeader/TreeNode
        // katalogda tanımlıydı, çağrılmıyordu (rakip analizin tespiti)
        {
            auto itT = c->events.find("Toggled");
            if (itT != c->events.end() && !itT->second.empty())
                ctx.body << "    if (" << c->name << ".Toggled) " << itT->second << "();   // v8.13 Toggled\n";
        }
        ctx.body << "    " << c->name << ".End();   // child dengesi — her zaman\n";
        ctx.decls << "    IMOD::" << t << " " << c->name << ";\n";
    }
    else if (t == "TabBar") {
        Bind(ctx, c, "Text = " + ULabel(c, "Text", "Sekmeler"));   // ## sonekli tabbar kimliği
        // BOYUT UYGULA (W+H): sekmeler W×H child bölgesine çizilir (canvas aynı).
        Bind(ctx, c, "Size = " + FVec2(c->w ? c->w : (int)strtol(NumOf(c, "Width", "400").c_str(), nullptr, 10),
                                        c->h ? c->h : (int)strtol(NumOf(c, "Height", "220").c_str(), nullptr, 10)));
        Bind(ctx, c, "Selected = 0");   // v8.13: aktif sekme defteri (TabChanged olayı)
        ctx.body << "    ImGui::SetCursorPos(" << pos << ");\n";
        ctx.body << "    if (" << c->name << ".Begin()) {\n";
        std::string items = StrOf(c, "Items", "Genel|Ayarlar");
        int tabIdx = 0;   // v8.13: hangi sekme açık — defter tutulur, değişince TabChanged
        for (auto& s : SplitW(Utf8ToWideStr(items), L'|')) {
            std::string title = WideStrToUtf8(s);
            ctx.body << "    if (ImGui::BeginTabItem(" << UPlain(title) << ")) {\n";
            ctx.body << "        if (" << c->name << ".Selected != " << tabIdx << ") { "
                     << c->name << ".Selected = " << tabIdx << "; "
                     << c->name << ".TabChanged = true; }   // v8.13\n";
            for (Ctrl* ch : m.ChildrenOf(const_cast<Ctrl*>(c))) {
                std::string owner = ch->Get("TabOwner", "");
                if (owner == title) EmitCtrl(ctx, ch);
            }
            ctx.body << "        ImGui::EndTabItem();\n    }\n";
            tabIdx++;
        }
        ctx.body << "    }\n";
        ctx.body << "    " << c->name << ".End();   // child dengesi — her zaman\n";
        // v8.13 — "TabChanged" (aktif sekme değişince): katalogda tanımlıydı,
        // çağrılmıyordu (rakip analizin tespiti). Bayrak çağrıda temizlenir.
        {
            auto itT = c->events.find("TabChanged");
            if (itT != c->events.end() && !itT->second.empty())
                ctx.body << "    if (" << c->name << ".TabChanged) { " << c->name << ".TabChanged = false; " << itT->second << "(); }   // v8.13 TabChanged\n";
            else
                ctx.body << "    " << c->name << ".TabChanged = false;   // v8.13: bayrak temizliği\n";
        }
        ctx.decls << "    IMOD::TabBar " << c->name << ";\n";
    }
    else if (t == "Popup") {
        Bind(ctx, c, "Text = " + ULabel(c, "Text", "Pencere"));    // modal başlığı + benzersiz kimlik
        ctx.body << "    " << c->name << ".Draw();\n";
        // v8.13 — "Opened"/"Closed": Popup katalogda tanımlıydı, çağrılmıyordu
        // (rakip analizin tespiti). ModalPopup Begin() geçiş bayraklarından okunur.
        {
            auto itO = c->events.find("Opened");
            if (itO != c->events.end() && !itO->second.empty())
                ctx.body << "    if (" << c->name << ".Opened) " << itO->second << "();   // v8.13 Opened\n";
            auto itC = c->events.find("Closed");
            if (itC != c->events.end() && !itC->second.empty())
                ctx.body << "    if (" << c->name << ".Closed) " << itC->second << "();   // v8.13 Closed\n";
        }
        ctx.decls << "    IMOD::ModalPopup " << c->name << ";\n";
    }
    else if (t == "Table") {
        Bind(ctx, c, "Text = " + ULabel(c, "Text", "Tablo"));      // ## sonekli tablo kimliği
        Bind(ctx, c, "Columns = " + std::to_string((int)strtol(NumOf(c, "Columns", "3").c_str(), nullptr, 10)));
        Bind(ctx, c, "Rows = " + std::to_string((int)strtol(NumOf(c, "Rows", "3").c_str(), nullptr, 10)));
        std::string heads;
        for (auto& s : SplitW(Utf8ToWideStr(StrOf(c, "Items", "Sütun1|Sütun2|Sütun3")), L'|')) {
            if (!heads.empty()) heads += ", ";
            heads += UPlain(WideStrToUtf8(s));
        }
        Bind(ctx, c, "Headers = { " + heads + " }");
        Bind(ctx, c, "Width = " + std::to_string(c->w > 0 ? c->w : 0));   // WYSIWYG genişlik
        ctx.body << "    ImGui::SetCursorPos(" << pos << ");\n";
        ctx.body << "    " << c->name << ".Draw();\n";
        ctx.decls << "    IMOD::Table " << c->name << ";\n";
    }
    else if (t == "Menu") {
        std::string menus;
        for (auto& s : SplitW(Utf8ToWideStr(StrOf(c, "Items", "Dosya|Düzen|Yardım")), L'|')) {
            if (!menus.empty()) menus += ", ";
            menus += UPlain(WideStrToUtf8(s));
        }
        std::string cmds;
        // v8.13 HATA DÜZELTİLDİ (rakip analizin tespiti): eski döngüde
        // cmds.empty() iken continue İLK öğede cmds hep boş olduğundan
        // TÜM komutları yutuyordu — menü komutları üretilen projeye HİÇ
        // gitmiyordu. Menus döngüsündeki doğru desen kullanılır.
        for (auto& s : SplitW(Utf8ToWideStr(StrOf(c, "Commands", "")), L'|')) {
            if (!cmds.empty()) cmds += ", ";
            cmds += UPlain(WideStrToUtf8(s));
        }
        Bind(ctx, c, "Menus = { " + menus + " }");
        Bind(ctx, c, "Commands = { " + cmds + " }");
        EmitEventCall(ctx, c, c->name + ".Draw()", "MenuClick");   // v8.13: özel ad saygısı
        ctx.decls << "    IMOD::MenuBarWrap " << c->name << ";\n";
    }
    else if (t == "Timer") {
        ctx.decls << "    IMOD::Timer " << c->name << ";   // Interval=" << StrOf(c, "Interval", "1000") << "ms\n";
        ctx.initlist << "    " << c->name << ".Interval = " << INum(StrOf(c, "Interval", "1000"), 1000) << ";\n";
        ctx.initlist << "    " << c->name << ".Enabled = " << (c->GetB("Enabled") ? "true" : "false") << ";\n";
        // v7.4: Interval/Enabled tasarım değerleri Reset'te de geri gelsin;
        // Tick bağlama + Timers kaydı yalnız YAPICIDA (tekrar push_back = çift tik!)
        ctx.resets  << "    " << c->name << ".Interval = " << INum(StrOf(c, "Interval", "1000"), 1000) << ";\n";
        ctx.resets  << "    " << c->name << ".Enabled = " << (c->GetB("Enabled") ? "true" : "false") << ";\n";
        ctx.resets  << "    " << c->name << ".accum = 0.0;   // sayaç da sıfırlansın\n";
        // v8.13: özel ad saygısı — Tick işleyicisi de kullanıcı adıyla bağlanır
        {
            auto itT = c->events.find("Tick");
            std::string hT = itT != c->events.end() && !itT->second.empty() ? itT->second : HandlerOf(c->name, "Tick");
            ctx.initlist << "    " << c->name << ".Tick = []{ " << hT << "(); };\n";
        }
        ctx.initlist << "    Timers.push_back(&" << c->name << ");\n";
    }
    else if (t == "FontRef") {
        Bind(ctx, c, "Name = " + UPlain(StrOf(c, "Text", "Arial")));
        Bind(ctx, c, "Size = " + FNum((float)atof(NumOf(c, "Size", "18").c_str())));
        Bind(ctx, c, std::string("Bold = ") + (c->GetB("Bold") ? "true" : "false"));
        ctx.decls << "    IMOD::FontRef " << c->name << ";\n";
        // v8.13 (rakip analizin tespiti): Resolve() HİÇ çağrılmıyordu, FontRef
        // işlevsizdi. Artık form YAPICISINDA bir kez yüklenir (atlas kurulmadan
        // ÖNCE — forms ilk kareden önce doğar): fonts/<Ad>.ttf denenir, olmazsa
        // Ad'in kendisi (tam yol). Kullanım: if (fontRef1.Push()) { ... } fontRef1.Pop();
        ctx.initlist << "    " << c->name << ".Load();   // v8.13: fontu gerçekten yükle\n";
    }
    else {
        ctx.body << "    /* bilinmeyen nesne: " << t << " " << c->name << " */\n";
    }

    if (disabled) ctx.body << "    ImGui::EndDisabled();\n";
    if (!stPop.empty()) ctx.body << stPop;
}

// ---------------------------------------------------------------------------
//  Form.cpp / Form.h üretimi
std::string EmitFormCpp(const std::string& formName, const Model& m, const PrevCode* prev) {
    EmitCtx ctx;
    ctx.m = &m;
    std::string title = m.formProps.count("Text") ? m.formProps.at("Text") : formName;
    std::string flags = FormFlagsOf(m);

    std::ostringstream o;
    o << "// " << formName << ".cpp — IMGUI_GOD_SSSTIER editöründen ÜRETİLDİ\n";
    o << "// SENKRON: Render() editör tarafından yeniden üretilir; işleyici\n";
    o << "// gövdeleri (aşağıda) SİZİNDİR — editör asla üzerine yazmaz.\n";
    o << "#include \"" << formName << ".h\"\n";
    // v7.4: DİĞER formların başlıkları — Find("Form2") işaretçisini kendi tipine
    // çevirip kontrollere erişmek (Form2* f2 = (Form2*)...g_app->Find("Form2"))
    // Form1.cpp içinde DERLENSİN diye (kullanıcı ek include yazmak zorunda kalmasın)
    for (auto& fo : forms::All())
        if (fo.name != formName) o << "#include \"" << fo.name << ".h\"\n";
    o << "\n";
    o << "//== IMGOD:INIT-BEGIN (editör üretimi — elle değiştirmeyin)\n";
    o << "void " << formName << "::Render() {\n";
    // ---- form stili (varsa) — canvas ile AYNI push dizisi (WYSIWYG) ----
    int _nStyleCol = 0, _nStyleVar = 0;
    {
        float f[4];
        if (objstyle::ParseHexColor(m.formProps.count("WindowBgColor") ? m.formProps.at("WindowBgColor") : "", f)) {
            o << "    ImGui::PushStyleColor(ImGuiCol_WindowBg, " << FVec4(f[0], f[1], f[2], f[3]) << ");\n";
            _nStyleCol++;
        }
        if (m.formProps.count("WindowRounding") && (float)atof(m.formProps.at("WindowRounding").c_str()) >= 0) {
            o << "    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, " << FNum((float)atof(m.formProps.at("WindowRounding").c_str())) << "f);\n";
            _nStyleVar++;
        }
        if (m.formProps.count("WindowBorderSize") && (float)atof(m.formProps.at("WindowBorderSize").c_str()) >= 0) {
            o << "    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, " << FNum((float)atof(m.formProps.at("WindowBorderSize").c_str())) << "f);\n";
            _nStyleVar++;
        }
    }
    // v7.5 "Panel: YOK" → çerçeve YOK: form KENDİ penceresi — ImGui penceresi
    // müşteri alanını doldurur; başlık çubuğundan SÜRÜKLENİR (WM_NCHITTEST),
    // kenarlardan boyutlanır; küçük X formu TAM kapatır (CloseForm).
    // v7.8: DLL'de panel ayarı NE olursa olsun HER FORM kendi penceresinde çizilir
    // (pinned ImGui: (0,0) + DisplaySize + NoMove/NoResize + küçük X):
    //   * DLL + Panel: VAR → OS penceresi OYUN penceresinin İÇİNDE hapsolur
    //   * DLL + Panel: YOK → OS penceresi bağımsız (dışarı sürüklenebilir)
    // EXE değişmedi: VAR = konak pencere İÇİNDE YÜZEN form; YOK = kendi penceresi.
    bool ownWin = forms::ProjectDll() || !forms::PanelApp();
    const bool dllScene = forms::ProjectDll() && forms::PanelScene();   // v8.0: SCENE tasarımı
    if (dllScene) ownWin = true;   // v8.0: SCENE'de pencere tarafı YOK mimarisi; sahne tarafı çalışma anında
    if (ownWin) {
        if (dllScene) {
            // v8.0 "Panel: SCENE" — form İKİ görünümlü (çalışma anında F9 ile değişir):
            //   Floating=true  → SAHNEDE : serbest yüzen ImGui penceresi (oyun sahnesinin içinde)
            //   Floating=false → PENCEREDE: pinned — OS penceresini doldurur (F9 DIŞARIDA)
            std::string ownFlagsS = flags;
            if (ownFlagsS != "0") {
                size_t bar = ownFlagsS.find('|');
                ownFlagsS = (bar == std::string::npos) ? "" : ownFlagsS.substr(bar + 1);
            } else ownFlagsS.clear();
            o << "    bool _open = true;   // v8.0: küçük X (sahnede de pencerede de TAM kapatır)\n";
            o << "    if (IMOD::g_app && IMOD::g_app->Floating) {\n";
            o << "        // --- SAHNE (Panel: SCENE): oyunun sahnesinde yüzen pencere ---\n";
            o << "        ImGui::SetNextWindowSize(ImVec2(" << m.formW << ", " << m.formH << "), ImGuiCond_FirstUseEver);\n";
            o << "        if (!ImGui::Begin(u8\"" << EscCppUtf8(title) << "\", &_open, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) { ImGui::End(); return; }\n";
            o << "    } else {\n";
            o << "        // --- PENCERE (F9 DIŞARIDA): OS penceresini doldur (pinned) ---\n";
            o << "        ImGui::SetNextWindowPos(ImVec2(0, 0));\n";
            o << "        ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);\n";
            o << "        if (!ImGui::Begin(u8\"" << EscCppUtf8(title) << "\", &_open, "
              << (ownFlagsS.empty() ? std::string("") : ownFlagsS + " | ")
              << "ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | "
                 "ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus)) { ImGui::End(); return; }\n";
            o << "    }\n";
            o << "    if (false) { ImGui::End();   // v8.0 kuyruk uyumu: payla\305\237\304\261lan \"return; }\" sat\304\261r\304\261 bu \303\266l\303\274 blo\304\237a ba\304\237lan\304\261r (etkisiz)\n";
        } else {
        // v7.6 "Panel: YOK" → HER FORM kendi çerçevesiz penceresinde (main.cpp
        // pencereyi açar; ImGui penceresi müşteri alanını doldurur). Başlık çubuğu
        // pencereyi TAŞIR (WM_NCHITTEST), KÜÇÜK standart X düğmesi formu TAM
        // kapatır (CloseForm — durum sıfırlanır). "Panel: VAR" → konak penceresi
        // İÇİNDE yüzen ImGui penceresi (klasik mod).
        std::string ownFlags = flags;
        if (ownFlags != "0") {
            size_t bar = ownFlags.find('|');
            ownFlags = (bar == std::string::npos) ? "" : ownFlags.substr(bar + 1);   // "0 | X" → "X"
        } else ownFlags.clear();
        o << "    bool _open = true;   // v7.6: X düğmesi (ImGui'nin küçük standart kapatması)\n";
        o << "    ImGui::SetNextWindowPos(ImVec2(0, 0));\n";
        o << "    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);\n";
        o << "    if (!ImGui::Begin(u8\"" << EscCppUtf8(title) << "\", &_open, "
          << (ownFlags.empty() ? std::string("") : ownFlags + " | ")
          << "ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | "
             "ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus)) { ImGui::End();\n";
        }
    } else {
        o << "    ImGui::SetNextWindowSize(ImVec2(" << m.formW << ", " << m.formH << "), ImGuiCond_FirstUseEver);\n";
        o << "    if (!ImGui::Begin(u8\"" << EscCppUtf8(title) << "\", nullptr, " << flags << ")) { ImGui::End();\n";
    }
    if (_nStyleVar > 0) o << "        ImGui::PopStyleVar(" << _nStyleVar << ");\n";
    if (_nStyleCol > 0) o << "        ImGui::PopStyleColor(" << _nStyleCol << ");\n";
    o << "        return; }\n";
    // üst-seviye nesneler (parent=null) — üstte kalan son
    std::vector<Ctrl*> tops;
    for (Ctrl* c : m.ctrls) if (!c->parent) tops.push_back(c);
    for (Ctrl* c : tops) EmitCtrl(ctx, c);
    EmitRadioGroupSync(ctx, m);   // v8.13: radyo grubu senkronu — tüm kontrollerden SONRA
    o << ctx.body.str();
    o << "    ImGui::End();\n";
    if (_nStyleVar > 0) o << "    ImGui::PopStyleVar(" << _nStyleVar << ");\n";
    if (_nStyleCol > 0) o << "    ImGui::PopStyleColor(" << _nStyleCol << ");\n";
    if (ownWin)
        o << "    if (!_open) IMOD::g_app->CloseForm(\"" << formName << "\");   // v7.6: X → TAM kapatma (durum sıfırlanır)\n";
    o << "}\n";
    o << "//== IMGOD:INIT-END\n\n";
    // olay işleyicileri — v7.1: eski dosyada gövde VARSA olduğu gibi korunur
    o << "//== IMGOD:HANDLERS-BEGIN\n";
    std::set<std::string> emitted;
    for (Ctrl* c : m.ctrls) {
        const ElementDef* def = g_catalog.Find(c->type);
        if (!def) continue;
        for (auto& ev : def->events) {
            auto it = c->events.find(ev.name);
            std::string h = it != c->events.end() && !it->second.empty() ? it->second : HandlerOf(c->name, ev.name);
            if (!emitted.insert(h).second) continue;
            bool hasPrev = prev && prev->handlerBodies.count(h) > 0;
            if (hasPrev) {
                o << prev->handlerBodies.find(h)->second << "\n";   // kullanıcının gövdesi — DOKUNMA
            } else {
                o << "void " << formName << "::" << h << "() {\n";
                o << "    // TODO: " << c->name << " → " << ev.name << " (" << ev.desc << ") — kodunuzu yazın\n";
                // v7.3: Click işleyicilerine form geçiş ipucu — gerçek form adlarıyla
                if (ev.name == "Click") {
                    std::string other;
                    for (auto& fo : forms::All())
                        if (fo.name != formName) { other = fo.name; break; }
                    if (!other.empty())
                        o << "    // Form geçişi: IMOD::g_app->GotoForm(\"" << other << "\");  // diğerlerini kapatır, " << other << "'yi açar\n"
                           << "    // Tam kapatma: IMOD::g_app->CloseForm(\"" << other << "\");  // tekrar açınca SIFIRLANIR\n";
                }
                o << "}\n\n";
            }
        }
    }
    // form olayları (Load)
    for (auto& kv : m.formEvents) {
        std::string h = kv.second.empty() ? HandlerOf(formName, kv.first) : kv.second;
        if (!emitted.insert(h).second) continue;
        if (prev && prev->handlerBodies.count(h)) {
            o << prev->handlerBodies.find(h)->second << "\n";
        } else {
            o << "void " << formName << "::" << h << "() {\n    // TODO: form " << kv.first << " olayı\n}\n\n";
        }
    }
    // yetim gövdeler: tasarımdan silinmiş nesnenin işleyicisi — M2God gibi
    // gövde KORUNUR ve AKTİF kalır (prototipi Form.h'ye de eklenir → derlenir;
    // kod kaybı yok, istenirse elle silinir)
    if (prev) {
        for (auto& kv : prev->handlerBodies) {
            if (emitted.count(kv.first)) continue;
            o << "// (nesne tasarımdan silindi — gövde korundu: " << kv.first << ")\n";
            o << kv.second << "\n";
        }
    }
    o << "//== IMGOD:HANDLERS-END\n\n";
    // yapıcı: timer kayıtları + child içerik senkronları
    o << formName << "::" << formName << "() {\n";
    o << ctx.initlist.str();
    o << "}\n";
    o << formName << "::~" << formName << "() {}\n";
    // v7.4 — CloseForm("Form") bu gövdeyi çağırır: TÜM nesneler tasarım değerine
    // döner (TextBox yazısı silinir, ComboBox seçimi sıfırlanır...). Formu TAM
    // kapatıp yeniden doğurmak = bu gövde + OnLoad yeniden çalışması.
    {
        std::string rb = ctx.resets.str();
        o << "void " << formName << "::Reset() {\n";
        if (!rb.empty()) o << rb;
        else o << "    // (formda durumlu nesne yok — sıfırlanacak bir şey de yok)\n";
        o << "}\n";
    }
    if (prev && !prev->onLoadBody.empty())
        o << prev->onLoadBody;            // kullanıcının OnLoad gövdesi — korunur
    else
        o << "void " << formName << "::OnLoad() {\n    // TODO: form yüklendiğinde çalışacak kod\n}\n";
    return o.str();
}

std::string EmitFormH(const std::string& formName, const Model& m, const PrevCode* prev) {
    EmitCtx ctx;
    ctx.m = &m;
    // decls için tipler (render üretmeden decl toplamak için)
    std::ostringstream o;
    o << "// " << formName << ".h — IMGUI_GOD_SSSTIER editöründen ÜRETİLDİ\n";
    o << "#pragma once\n#include \"Global.h\"\n\n";
    o << "struct " << formName << " : IMOD::FormBase {\n";
    // nesneler — decl string'ini topla (render emit etmeden sadece decls doldurmak için
    // ayrı bir ctx ile tarama)
    EmitCtx dctx;
    dctx.m = &m;   // KRİTİK: model bağlanmadan konteyner çocuk taraması null modelle çökerdi
    // HATA DÜZELTİLDİ (5. tur): eski kod TÜM ctrls'i dolaşıyordu — konteyner
    // EmitCtrl'i çocuklarını da özyinelemeli eklediğinden çocuklar İKİ KEZ
    // decl edilip Form1.h'te çift bildirim (derleme hatası) üretiyordu.
    // Button decl'i yorum olduğundan eski testler bunu yakalayamadı; TextBox
    // gerçek bildirim üretince ortaya çıktı. Artık yalnız KÖK nesneler
    // dolaşılır — konteyner özyinelemesi çocukları zaten ekler.
    for (Ctrl* c : m.ctrls) if (!c->parent) EmitCtrl(dctx, c);
    o << dctx.decls.str();
    // handler prototipleri
    std::set<std::string> emitted;
    for (Ctrl* c : m.ctrls) {
        const ElementDef* def = g_catalog.Find(c->type);
        if (!def) continue;
        for (auto& ev : def->events) {
            auto it = c->events.find(ev.name);
            std::string h = it != c->events.end() && !it->second.empty() ? it->second : HandlerOf(c->name, ev.name);
            if (emitted.insert(h).second) o << "    void " << h << "();   // " << c->name << ": " << ev.desc << "\n";
        }
    }
    for (auto& kv : m.formEvents) {
        std::string h = kv.second.empty() ? HandlerOf(formName, kv.first) : kv.second;
        if (emitted.insert(h).second) o << "    void " << h << "();   // form olayı: " << kv.first << "\n";
    }
    // v7.1 — yetim işleyici prototipleri (nesne silinse de gövde derlensin)
    if (prev) {
        for (auto& kv : prev->handlerBodies) {
            if (emitted.count(kv.first)) continue;
            o << "    void " << kv.first << "();   // (silinmiş nesneden kalan — gövde korundu)\n";
            emitted.insert(kv.first);
        }
    }
    o << "    void OnLoad() override;\n";
    o << "    void Reset() override;   // v7.4: CloseForm çağırır — tasarım durumuna döner\n";
    o << "    " << formName << "();\n";
    o << "    ~" << formName << "() override;   // vtable bu TU'da bağlanır\n";
    o << "    void Render() override;\n";
    o << "};\n";
    return o.str();
}

// ---------------------------------------------------------------------------
//  Global.h — IMOD SDK (v7.4 adı; IMOD eski ad) (M2God sarmalayıcı ruhu, ImGui evreni)
std::string EmitGlobalH() {
    return R"IGODSDK(// ============================================================================
// Global.h — IMOD SDK v2 (IMGUI GOD SSS TIER — API adı: IMOD, v7.4)
// WinForms benzeri sözdizimiyle ImGui nesneleri: button1->Text, slider1->Value
// Tema paletleri (GOD OPS / Midnight Steel / Ammo Tan), Timer, çok formlu runtime.
// v7.4: IGOD → IMOD yeniden adlandırıldı (eski IGOD:: adı alias olarak yaşar),
//       CloseForm (tam kapatma — state sıfırlanır), Panel:YOK (kendi çerçevesiz
//       penceresi) modu.
// ImGui >= 1.90 ile derlenir (ürün 1.91.8 ile test edildi).
// ============================================================================
#pragma once
#include "imgui.h"
#include <windows.h>
#include <cstring>
#include <string>
#include <vector>
#include <functional>
#include <cmath>

namespace IMOD {

// —— ortak yardımcı ———————————————————————————————————————————————————
// etiketi avail genişliğine sığdır (taşarsa "..." ile kısalt, UTF-8 güvenli).
// Editör canvas'ı AYNI algoritmayı kullanır (WYSIWYG).
inline std::string FitTextToWidth(const std::string& text, float avail) {
    if (avail <= 8.0f) return text;
    if (ImGui::CalcTextSize(text.c_str(), NULL, true).x <= avail) return text;
    const std::string ell = "...";
    float budget = avail - ImGui::CalcTextSize(ell.c_str()).x;
    size_t i = 0;
    while (i < text.size()) {
        size_t len = 1;
        unsigned char ch = (unsigned char)text[i];
        if (ch >= 0xF0) len = 4; else if (ch >= 0xE0) len = 3; else if (ch >= 0xC0) len = 2;
        if (i + len > text.size()) len = text.size() - i;
        if (ImGui::CalcTextSize(text.c_str(), text.c_str() + i + len, true).x > budget) break;
        i += len;
    }
    std::string out = text.substr(0, i);
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out + ell;
}

// —— 6. TUR ortak yardımcı —————————————————————————————————————————————
// Tek-satır çerçeve ailesi yüksekliği: FramePadding.y = (h - FontSize) * 0.5
// → çerçeve satırı h olur. Editör canvas'ı AYNI dönüşümü uygular (WYSIWYG):
// TextBox/InputInt/InputFloat/Combo/Slider*/Drag* + Checkbox/RadioButton.
// h <= 0 ya da fontSize'den küçükse push YOK (ImGui varsayılan yükseklik).
inline bool PushFrameHeight(float h) {
    if (h <= 0) return false;
    float padY = (h - ImGui::GetFontSize()) * 0.5f;
    if (padY < 0.0f) return false;
    ImVec2 fp = ImGui::GetStyle().FramePadding;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(fp.x, padY));
    return true;
}

// —— nesne sarmalayıcıları ---------------------------------------------------
struct Button {
    std::string Text;  ImVec2 SizeArg = ImVec2(0, 0);
    bool Hovered = false, Held = false, Clicked = false;
    Button() {}
    Button(const std::string& t, ImVec2 sz) : Text(t), SizeArg(sz) {}
    bool Draw() {
        Clicked = ImGui::Button(Text.c_str(), SizeArg);
        Hovered = ImGui::IsItemHovered();
        Held = ImGui::IsItemActive();
        return Clicked;
    }
    bool Draw(const ImVec2& at) {
        ImGui::SetCursorPos(at);
        return Draw();
    }
};
struct Checkbox {
    std::string Text;  bool Checked = false;
    bool Checked0 = false;         // tasarım başlangıcı (her karede senkron — editör WYSIWYG)
    float Width = 0, Height = 0;   // tasarım boyutu (WYSIWYG — canvas aynı dönüşümü uygular)
    Checkbox() {}
    Checkbox(const std::string& t, bool v) : Text(t), Checked(v), Checked0(v) {}
    bool Draw() {
        if (Checked0) { Checked = true; Checked0 = false; }
        bool prev = Checked;
        // BOYUT (WYSIWYG): yükseklik → FramePadding ölçekleme (kare + satır büyür);
        // genişlik → etiket sığdırma. Editör canvas'ı birebir aynı yapar.
        bool padPush = PushFrameHeight(Height);
        float square = ImGui::GetFrameHeight();
        std::string shown = Text;
        if (Width > 0)
            shown = FitTextToWidth(Text, Width - square - ImGui::GetStyle().FramePadding.x * 2.0f);
        ImGui::Checkbox(shown.c_str(), &Checked);
        if (padPush) ImGui::PopStyleVar();
        return Checked != prev;
    }
};
struct RadioButton {
    std::string Text;  bool Active = false;
    float Width = 0, Height = 0;   // tasarım boyutu (WYSIWYG)
    bool Draw() {
        bool padPush = PushFrameHeight(Height);
        float square = ImGui::GetFrameHeight();
        std::string shown = Text;
        if (Width > 0)
            shown = FitTextToWidth(Text, Width - square - ImGui::GetStyle().FramePadding.x * 2.0f);
        bool clicked = ImGui::RadioButton(shown.c_str(), Active);
        if (clicked) Active = true;   // v8.13: tıklamada SEÇİLİR (WinForms davranışı — eski kod tıklamayı YUTUYORDU)
        if (padPush) ImGui::PopStyleVar();
        return clicked;
    }
};
struct SliderFloat {
    std::string Text = "Değer";  float Value = 0, Min = 0, Max = 100;
    std::string Format = "%.1f";  float Width = 0, Height = 0;   // >0: tasarımdan boyut (WYSIWYG)
    SliderFloat() {}
    SliderFloat(const std::string& t, float v, float mn, float mx) : Text(t), Value(v), Min(mn), Max(mx) {}
    bool Draw() {
        // 6. TUR: yükseklik FramePadding ölçeklemesi — editör canvas'ı aynı
        // dönüşümü uygular (WYSIWYG). IMOD::PushFrameHeight yardımcısı ortak.
        bool padPush = PushFrameHeight(Height);
        if (Width > 0) ImGui::SetNextItemWidth(Width);
        bool ch = ImGui::SliderFloat(Text.c_str(), &Value, Min, Max, Format.c_str());
        if (padPush) ImGui::PopStyleVar();
        return ch;
    }
};
struct SliderInt {
    std::string Text = "Değer";  int Value = 0, Min = 0, Max = 100;
    std::string Format = "%d";  float Width = 0, Height = 0;   // >0: tasarımdan boyut
    bool Draw() {
        bool padPush = PushFrameHeight(Height);
        if (Width > 0) ImGui::SetNextItemWidth(Width);
        bool ch = ImGui::SliderInt(Text.c_str(), &Value, Min, Max, Format.c_str());
        if (padPush) ImGui::PopStyleVar();
        return ch;
    }
};
struct DragFloat {
    std::string Text = "Değer";  float Value = 0, Min = 0, Max = 100, Speed = 1;
    float Width = 0, Height = 0;   // >0: tasarımdan boyut (WYSIWYG)
    bool Draw() {
        bool padPush = PushFrameHeight(Height);
        if (Width > 0) ImGui::SetNextItemWidth(Width);
        bool ch = ImGui::DragFloat(Text.c_str(), &Value, Speed, Min, Max);
        if (padPush) ImGui::PopStyleVar();
        return ch;
    }
};
struct DragInt {
    std::string Text = "Değer";  int Value = 0, Min = 0, Max = 100; float Speed = 1;
    float Width = 0, Height = 0;   // >0: tasarımdan boyut
    bool Draw() {
        bool padPush = PushFrameHeight(Height);
        if (Width > 0) ImGui::SetNextItemWidth(Width);
        bool ch = ImGui::DragInt(Text.c_str(), &Value, Speed, Min, Max);
        if (padPush) ImGui::PopStyleVar();
        return ch;
    }
};
struct InputText {
    std::string Text = "Yazı";   std::string Value;  std::string Hint;
    bool Password = false;  bool ReadOnly = false;
    float Width = 0;   // >0: tasarımdan genişlik (WYSIWYG)
    float Height = 0;  // 6. TUR: >0: tasarımdan yükseklik — FramePadding ölçekleme
    char Buf[512] = {};  bool InitBuf = false;  bool EnterPressed = false;
    InputText() {}
    bool Draw() {
        if (!InitBuf) { snprintf(Buf, sizeof Buf, "%s", Value.c_str()); InitBuf = true; }
        ImGuiInputTextFlags fl = 0;
        if (Password) fl |= ImGuiInputTextFlags_Password;
        if (ReadOnly) fl |= ImGuiInputTextFlags_ReadOnly;
        bool padPush = PushFrameHeight(Height);
        if (Width > 0) ImGui::SetNextItemWidth(Width);
        bool ch = ImGui::InputText(Text.c_str(), Buf, sizeof Buf, fl);
        if (padPush) ImGui::PopStyleVar();
        if (!Hint.empty() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Hint.c_str());
        EnterPressed = ImGui::IsItemEdited() && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsItemDeactivated());
        if (ch) Value = Buf;
        return ch;
    }
};
struct InputTextMultiline {
    std::string Text = "Not";   std::string Value;  bool ReadOnly = false;  ImVec2 Size = ImVec2(280, 120);
    char Buf[4096] = {};  bool InitBuf = false;
    bool Draw() {
        if (!InitBuf) { snprintf(Buf, sizeof Buf, "%s", Value.c_str()); InitBuf = true; }
        ImGuiInputTextFlags _fl = ReadOnly ? ImGuiInputTextFlags_ReadOnly : 0;
        bool ch = ImGui::InputTextMultiline(Text.c_str(), Buf, sizeof Buf, Size, _fl);
        if (ch) Value = Buf;
        return ch;
    }
};
struct InputInt {
    std::string Text = "Sayı";  int Value = 0, Step = 1;
    float Width = 0, Height = 0;   // >0: tasarımdan boyut (WYSIWYG)
    bool Draw() {
        bool padPush = PushFrameHeight(Height);
        if (Width > 0) ImGui::SetNextItemWidth(Width);
        bool ch = ImGui::InputInt(Text.c_str(), &Value, Step);
        if (padPush) ImGui::PopStyleVar();
        return ch;
    }
};
struct InputFloat {
    std::string Text = "Sayı";  float Value = 0; float Step = 1;
    float Width = 0, Height = 0;   // >0: tasarımdan boyut (WYSIWYG)
    bool Draw() {
        bool padPush = PushFrameHeight(Height);
        if (Width > 0) ImGui::SetNextItemWidth(Width);
        bool ch = ImGui::InputFloat(Text.c_str(), &Value, Step);
        if (padPush) ImGui::PopStyleVar();
        return ch;
    }
};
struct Combo {
    std::string Text = "Seçim";  std::vector<std::string> Items;  int Selected = 0;
    float Width = 0, Height = 0;   // >0: tasarımdan boyut (WYSIWYG — SetNextItemWidth + FramePadding)
    Combo() {}
    Combo(const std::vector<std::string>& it) : Items(it) {}
    bool Draw() {
        const char* cur = (Selected >= 0 && Selected < (int)Items.size()) ? Items[Selected].c_str() : "";
        bool padPush = PushFrameHeight(Height);
        if (Width > 0) ImGui::SetNextItemWidth(Width);
        bool ch = false;
        if (ImGui::BeginCombo(Text.c_str(), cur)) {
            for (int i = 0; i < (int)Items.size(); i++) {
                bool sel = (i == Selected);
                if (ImGui::Selectable(Items[i].c_str(), sel) && !sel) { Selected = i; ImGui::EndCombo(); if (padPush) ImGui::PopStyleVar(); return true; }
                if (sel) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        if (padPush) ImGui::PopStyleVar();
        return ch;
    }
};
struct ListBox {
    std::string Text = "Liste";  std::vector<std::string> Items;  int Selected = 0;  int HeightItems = 5;
    ImVec2 Size = ImVec2(0, 0);   // tasarım boyutu — y<=0: HeightItems'ten otomatik (WYSIWYG)
    // v8.13 HATA DÜZELTİLDİ (rakip analizin tespiti): Draw() her durumda
    // 'return false' döndürüyordu — SelectionChanged ASLA tetiklenmiyordu.
    // Artık seçim DEĞİŞİNCE true döner (üretim: if (Draw()) handler()).
    bool Draw() {
        bool changed = false;
        ImVec2 sz = Size;
        if (sz.y <= 0.0f)
            sz.y = ImGui::GetTextLineHeightWithSpacing() * (HeightItems + 0.25f) + ImGui::GetStyle().FramePadding.y * 2.0f;
        if (ImGui::BeginListBox(Text.c_str(), sz)) {
            for (int i = 0; i < (int)Items.size(); i++) {
                bool sel = (i == Selected);
                if (ImGui::Selectable(Items[i].c_str(), sel) && !sel) { Selected = i; changed = true; }
                if (sel) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndListBox();
        }
        return changed;
    }
};
struct ColorEdit4 {
    std::string Text = "Renk";  ImVec4 Col = ImVec4(1, 1, 1, 1);
    float Width = 0;   // >0: tasarımdan genişlik (WYSIWYG — girişli kip)
    bool NoInputs = true;   // true: yalnız renk karesi (canvas ile aynı kip)
    bool Draw() {
        if (Width > 0 && !NoInputs) ImGui::SetNextItemWidth(Width);
        return ImGui::ColorEdit4(Text.c_str(), &Col.x, NoInputs ? ImGuiColorEditFlags_NoInputs : 0);
    }
};
struct ProgressBar {
    float Value = 0.5f;  std::string Overlay;  ImVec2 Size = ImVec2(200, 18);
    void Draw() {
        char buf[256]; buf[0] = 0;
        if (!Overlay.empty()) snprintf(buf, sizeof buf, "%s", Overlay.c_str());
        ImGui::ProgressBar(Value, Size, buf[0] ? buf : nullptr);
    }
};
// BOYUTLU AYRAÇ — W×H dolgu çubuğu (ImGuiCol_Separator rengiyle). Editör canvas'ı
// AYNI çubuğu çizer (WYSIWYG). "Kullanıcı: seperator ince çubuk gibi, büyütüp
// küçültemiyorum" — artık gerçek boyutlandırılabilir ayraç.
struct Separator {
    ImVec2 Size = ImVec2(200, 2);
    void Draw() {
        ImGui::Dummy(Size);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                          ImGui::GetColorU32(ImGuiCol_Separator));
    }
};
// BOYUTLU METİN AYRAÇ — metin + w'ye kadar çizgi. ImGui::SeparatorText mevcut
// pencere genişliğine yayıldığından w'lik sıfır-dolgu child'ına alınır.
struct SeparatorText {
    std::string Text = "Bölüm";  float Width = 0;   // 0 = mevcut genişlik
    bool Wrapped = false;
    void Draw() {
        if (Width <= 0) { ImGui::SeparatorText(Text.c_str()); return; }
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::BeginChild((Text + "_stw").c_str(), ImVec2(Width, 0.0f), ImGuiChildFlags_AutoResizeY);
        ImGui::SeparatorText(Text.c_str());
        ImGui::EndChild();
        ImGui::PopStyleVar();
    }
};
// BOYUTLU MADDE METNİ — BulletText kaydırmayı yok sayar: genişlik etiketi
// w'ye sığacak şekilde kısaltır (editör canvas'ı aynı FitTextToWidth'ı kullanır).
struct BulletText {
    std::string Text = "Madde";  float Width = 0;   // 0 = içerik genişliği
    void Draw() {
        std::string shown = Text;
        if (Width > 0)
            shown = FitTextToWidth(Text, Width - (ImGui::GetFontSize() + ImGui::GetStyle().FramePadding.x * 2.0f));
        ImGui::BulletText("%s", shown.c_str());
    }
};
struct PlotLines {
    std::string Text = "Grafik";  std::vector<float> Data;  float ScaleMin = 0, ScaleMax = 1; ImVec2 Size = ImVec2(280, 120);
    void Draw() {
        ImGui::PlotLines(Text.c_str(), Data.data(), (int)Data.size(), 0, nullptr, ScaleMin, ScaleMax, Size);
    }
};
struct PlotHistogram {
    std::string Text = "Histogram";  std::vector<float> Data;  ImVec2 Size = ImVec2(280, 120);
    void Draw() { ImGui::PlotHistogram(Text.c_str(), Data.data(), (int)Data.size(), 0, nullptr, FLT_MAX, FLT_MAX, Size); }
};
// konteynerler
struct ChildWindow {
    std::string Text = "Child";  ImVec2 Size = ImVec2(300, 200);  bool Border = true;
    bool Hovered = false;   // v8.13: fare bu child üzerinde mi (Hovered olayı)
    bool Begin() {
        ImGuiChildFlags cf = Border ? ImGuiChildFlags_Borders : 0;
        bool ok = ImGui::BeginChild(Text.c_str(), Size, cf);
        Hovered = ImGui::IsWindowHovered();   // v8.13: child İÇİNDE ölçülür (End sonrası son öğe artık child DEĞİL)
        return ok;
    }
    void End() { ImGui::EndChild(); }
};
struct GroupBox {
    std::string Text = "Grup";  std::string Id;  ImVec2 Size = ImVec2(320, 160);
    // 6. TUR DÜZELTİLDİ: çerçeve/başlık dikdörtgeni BEGIN'de (child penceresinden)
    // alınır. Eski kod çocuklar çizildikten SONRA GetItemRectMin alıyordu → SON
    // ÇOCUĞUN dikdörtgeni geliyordu → çerçeve/başlık yanlış yerde (başlık
    // son çocuğun ÜZERİNE çizilirdy). Editör canvas'ı aynı düzeltmeyi içerir.
    ImVec2 RectMin = ImVec2(0, 0), RectMax = ImVec2(0, 0);
    bool Begin() {
        // WinForms GroupBox görünümü: çerçeveli child + üst kenarda başlık
        // Id boşsa Text+"_grp" — editör üretimi benzersiz Id bağlar
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 4.0f);
        ImGui::BeginChild(Id.empty() ? (Text + "_grp").c_str() : (Id + "_grp").c_str(), Size, ImGuiChildFlags_Borders);
        RectMin = ImGui::GetWindowPos();
        ImVec2 wsz = ImGui::GetWindowSize();
        RectMax = ImVec2(RectMin.x + wsz.x, RectMin.y + wsz.y);
        return true;
    }
    void End() {
        // çocuklar kapandı: çerçeve + başlık çiz (Begin'de alınan child dikdörtgesi)
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 rmin = RectMin, rmax = RectMax;
        dl->AddRect(rmin, rmax, ImGui::GetColorU32(ImGuiCol_Border), 4.0f);
        ImVec2 ts = ImGui::CalcTextSize(Text.c_str());
        ImVec2 lp = ImVec2(rmin.x + 8, rmin.y - ts.y * 0.5f);
        dl->AddRectFilled(ImVec2(lp.x - 4, lp.y - 1), ImVec2(lp.x + ts.x + 4, lp.y + ts.y + 1), ImGui::GetColorU32(ImGuiCol_WindowBg));
        dl->AddText(lp, ImGui::GetColorU32(ImGuiCol_Text), Text.c_str());
    }
};
struct Panel {
    // WinForms Panel karşılığı: kenarlıklı child bölge (bağımsız kaydırılabilir
    // yüzey). Text yalnızca benzersiz child kimliği için ("Görünür##panel1").
    std::string Text = "Panel";  ImVec2 Size = ImVec2(300, 200);
    bool Border = true;  float Rounding = -1.0f;
    bool Hovered = false;   // v8.13: fare bu panel üzerinde mi (Hovered olayı)
    bool Begin() {
        if (Rounding >= 0.0f) ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, Rounding);
        ImGuiChildFlags cf = Border ? ImGuiChildFlags_Borders : 0;
        bool ok = ImGui::BeginChild(Text.c_str(), Size, cf);
        Hovered = ImGui::IsWindowHovered();   // v8.13: panel İÇİNDE ölçülür
        return ok;
    }
    void End() {
        ImGui::EndChild();
        if (Rounding >= 0.0f) ImGui::PopStyleVar();
    }
};
struct CollapsingHeader {
    std::string Text = "Başlık";  bool DefaultOpen = true;
    float Width = 0;   // >0: başlık bu genişlikte sınırlanır (child-clip — WYSIWYG)
    bool Wrapped = false, WasOpen = false, Toggled = false, Init = false;   // v8.13: Toggled olayı
    bool Begin() {
        if (Width > 0) {
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
            ImGui::BeginChild((Text + "_hcw").c_str(), ImVec2(Width, 0.0f), ImGuiChildFlags_AutoResizeY);
            Wrapped = true;
        }
        ImGuiTreeNodeFlags fl = DefaultOpen ? ImGuiTreeNodeFlags_DefaultOpen : 0;
        bool o = ImGui::CollapsingHeader(Text.c_str(), fl);
        Toggled = Init ? (o != WasOpen) : false;   // v8.13: aç/kapa DEĞİŞTİ — ilk kare yanlış alarm DEĞİL
        Init = true;
        WasOpen = o;
        return o;
    }
    // HER ZAMAN çağrılır (üretim: if (Begin()){çocuklar} End();) — child dengesi
    void End() { if (Wrapped) { ImGui::EndChild(); ImGui::PopStyleVar(); Wrapped = false; } }
};
struct TreeNode {
    std::string Text = "Düğüm";  bool DefaultOpen = false;
    float Width = 0;   // >0: düğüm bu genişlikte sınırlanır (child-clip — WYSIWYG)
    bool Wrapped = false, WasOpen = false, Toggled = false, Init = false;   // v8.13: Toggled olayı
    bool Begin() {
        if (Width > 0) {
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
            ImGui::BeginChild((Text + "_ncw").c_str(), ImVec2(Width, 0.0f), ImGuiChildFlags_AutoResizeY);
            Wrapped = true;
        }
        ImGuiTreeNodeFlags fl = DefaultOpen ? ImGuiTreeNodeFlags_DefaultOpen : 0;
        bool o = ImGui::TreeNodeEx(Text.c_str(), fl);
        Toggled = Init ? (o != WasOpen) : false;   // v8.13: aç/kapa DEĞİŞTİ — ilk kare yanlış alarm DEĞİL
        Init = true;
        WasOpen = o;
        return o;
    }
    // HER ZAMAN çağrılır — TreePop yalnız açıksa (dengeli)
    void End() {
        if (WasOpen) ImGui::TreePop();
        if (Wrapped) { ImGui::EndChild(); ImGui::PopStyleVar(); Wrapped = false; }
    }
};
struct TabBar {
    // BOYUT (WYSIWYG): sekmeler W×H sıfır-dolgu child bölgesine çizilir —
    // genişlik VE yükseklik tasarım boyutu. Editör canvas'ı aynı sarmalama.
    std::string Text = "Sekmeler";  ImVec2 Size = ImVec2(0, 0);
    bool BarOk = false;
    int  Selected = 0;      // v8.13: aktif sekme indeksi (üretim BeginTabItem bloklarında yazılır)
    bool TabChanged = false;   // v8.13: aktif sekme DEĞİŞTİ (TabChanged olayı — üretimde okunup temizlenir)
    bool Begin() {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::BeginChild((Text + "_tbw").c_str(), Size, ImGuiChildFlags_None);
        BarOk = ImGui::BeginTabBar((Text + "_tb").c_str(), ImGuiTabBarFlags_None);
        return BarOk;
    }
    void End() {
        if (BarOk) ImGui::EndTabBar();
        ImGui::EndChild();
        ImGui::PopStyleVar();
    }
};
struct ModalPopup {
    std::string Text = "Pencere";  bool OpenReq = false;
    bool WasOpen = false, Opened = false, Closed = false;   // v8.13: Opened/Closed olayları
    void Open() { OpenReq = true; }
    void Close() { OpenReq = false; ImGui::CloseCurrentPopup(); }
    bool Begin() {
        if (OpenReq && !ImGui::IsPopupOpen(Text.c_str()))
            ImGui::OpenPopup(Text.c_str());
        OpenReq = false;
        bool o = ImGui::BeginPopupModal(Text.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize);
        // v8.13: açılış/kapanış GEÇİŞLERİ — olaylar üretimde bu bayraklardan çağrılır
        Opened  = (o && !WasOpen);
        Closed  = (!o && WasOpen);
        WasOpen = o;
        return o;
    }
    void End() { ImGui::EndPopup(); }
    void Draw() {
        if (Begin()) {
            End();
        }
    }
};
struct Table {
    std::string Text = "Tablo";  int Columns = 3, Rows = 3;
    std::vector<std::string> Headers;
    float Width = 0;   // >0: tasarımdan genişlik (WYSIWYG — outer_size.x)
    void Draw() {
        ImVec2 outer(Width > 0 ? Width : 0.0f, 0.0f);
        if (ImGui::BeginTable((Text + "_tbl").c_str(), Columns, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg, outer)) {
            for (auto& h : Headers) ImGui::TableSetupColumn(h.c_str());
            ImGui::TableHeadersRow();
            for (int r = 0; r < Rows; r++) {
                ImGui::TableNextRow();
                for (int cidx = 0; cidx < Columns; cidx++) {
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted("-");
                }
            }
            ImGui::EndTable();
        }
    }
};
struct MenuBarWrap {
    std::vector<std::string> Menus;                  // "Dosya", "Düzen"...
    std::vector<std::string> Commands;               // "Dosya: Çıkış" biçiminde
    std::string LastCommand;                          // son tıklanan komut (MenuClick'te)
    bool Draw() {
        bool clicked = false;
        if (ImGui::BeginMenuBar()) {
            for (auto& m : Menus) {
                if (ImGui::BeginMenu(m.c_str())) {
                    for (auto& cmd : Commands) {
                        size_t c = cmd.find(':');
                        if (c == std::string::npos) continue;
                        std::string owner = cmd.substr(0, c);
                        std::string item = TrimA2(cmd.substr(c + 1));
                        if (owner != m) continue;
                        if (ImGui::MenuItem(item.c_str())) { LastCommand = m + ":" + item; clicked = true; }
                    }
                    ImGui::EndMenu();
                }
            }
            ImGui::EndMenuBar();
        }
        return clicked;
    }
    static std::string TrimA2(const std::string& s) {
        size_t a = 0, b = s.size();
        while (a < b && (s[a] == ' ')) a++;
        while (b > a && (s[b-1] == ' ')) b--;
        return s.substr(a, b - a);
    }
};
struct FontRef {
    std::string Name = "Arial";  float Size = 18;  bool Bold = false;
    ImFont* Font = nullptr;   // v8.13: yüklenen font (Push/Pop ile kullanılır)
    // v8.13 (rakip analizin tespiti): Resolve() hiç çağrılmıyordu — FontRef
    // işlevsizdi. Artık form yapıcısında Load() ile bir kez çağrılır: önce
    // proje fonts/ klasörü ("fonts/<Ad>.ttf") denenir, olmazsa Ad'in kendisi
    // (tam yol). Atlas KURULMUŞSA (TexID dolu) yeni font eklenmez — güvenli çık.
    ImFont* Resolve() {
        ImGuiIO& io = ImGui::GetIO();
        ImFontAtlas* atlas = io.Fonts;
        if (!atlas || atlas->TexID) return Font;   // doku hazır — geç yükleme riskli, dokunma
        std::string p = "fonts/" + Name + ".ttf";
        ImFont* f = atlas->AddFontFromFileTTF(p.c_str(), Size);
        if (!f) f = atlas->AddFontFromFileTTF(Name.c_str(), Size);
        if (f) Font = f;
        return Font;
    }
    void Load() { Resolve(); }              // v8.13: form yapıcısından çağrılır
    bool Push() { if (!Font) return false; ImGui::PushFont(Font); return true; }
    void Pop()  { if (Font) ImGui::PopFont(); }
};
// —— bileşenler ---------------------------------------------------------------
struct Timer {
    int Interval = 1000;     // ms
    bool Enabled = false;
    std::function<void()> Tick;
    double accum = 0.0;
    void FrameTick(float dtSec) {
        if (!Enabled || Interval <= 0) return;
        accum += dtSec * 1000.0;
        while (accum >= (double)Interval) {
            accum -= (double)Interval;
            if (Tick) Tick();
        }
    }
};
// —— form temeli + uygulama kütüğü --------------------------------------------
// v7.3: Name alanı + ada göre form arama/açma — formlar arası geçiş:
//   IMOD::g_app->GotoForm("Form2");  → diğerlerini kapatır, Form2'yi açar (geçiş)
//   IMOD::g_app->ShowForm("Form2");  → Form2'yi açar (diğerleri açık kalır)
//   IMOD::g_app->HideForm("Form1");  → yalnız Form1'i gizler (state HATIRLANIR)
// v7.4:
//   IMOD::g_app->CloseForm("Form2"); → Form2'yi TAMAMEN kapatır — bir daha
//                                     açıldığında tasarım durumundan başlar
//                                     (TextBox'a yazdığın yazı SİLİNİR)
//   IMOD::g_app->Find("Form2");      → FormBase* (İŞARETÇİ döner, integer değil!)
// v7.6 "Panel: YOK" → HER FORM kendi penceresinde: ShowForm yeni pencere açar,
//   başlıktaki küçük X düğmesi CloseForm ile aynı işi yapar (TAM kapatma).
//                                     kendi tipine çevirip kontrollere erişirsin:
//                                       Form2* f2 = (Form2*)IMOD::g_app->Find("Form2");
//                                       if (f2) f2->textBox1.Value = u8"selam";
struct FormBase {
    const char* Name = "";     // form adı ("Form1") — ShowForm/GotoForm aramasında
    int DesignW = 430, DesignH = 460;   // tasarım boyutu (Panel:YOK — pencere boyutu)
    const char* Title = "";    // tasarım başlığı (Panel:YOK — pencere/görev çubuğu başlığı)
    bool Loaded = false;
    bool Visible = false;
    std::vector<Timer*> Timers;
    virtual ~FormBase() {}
    virtual void Render() = 0;
    virtual void OnLoad() {}
    virtual void Reset() {}                 // v7.4: tasarım durumuna döner (CloseForm çağırır)
    void TickTimers(float dtSec) {
        for (auto* t : Timers) t->FrameTick(dtSec);
    }
    void Show() { Visible = true; Loaded = false; }
    void Hide() { Visible = false; }        // gizle — state yerinde kalır
    void Close() {                          // v7.4: TAM kapatma — state sıfırlanır
        Visible = false;
        Loaded = false;
        Reset();
    }
};
struct App {
    std::vector<FormBase*> Forms;
    // v7.6 "Panel: YOK" — main.cpp bağlar: HER FORM kendi çerçevesiz penceresinde
    // çizilir. Bu geri çağrı formun TÜM karesini yönetir (pencere açma, OnLoad,
    // Timer, Render, çizim + sunum) — doğru ImGui bağlamı aktifken çalışır.
    // nullptr = "Panel: VAR" (klasik konak pencere: formlar paylaşılan çerçevede
    // yüzen ImGui pencereleridir). ShowForm("Form2") → YOK modunda YENİ pencere.
    void (*HostFrame)(FormBase* f, float dtSec) = nullptr;
    bool Floating = false;   // v8.0: true = SAHNE modu — form OYUN SAHNESİNDE serbest yüzen
                             // ImGui penceresi olarak çizilir (dllmain.cpp F9 ile değiştirir)
    void Register(FormBase* f) { Forms.push_back(f); }
    void Frame(float dtSec) {
        for (auto* f : Forms) {
            if (!f->Visible) continue;
            if (HostFrame) { HostFrame(f, dtSec); continue; }   // v7.6: kendi penceresi
            if (!f->Loaded) { f->OnLoad(); f->Loaded = true; }
            f->TickTimers(dtSec);
            f->Render();
        }
    }
    bool AnyVisible() { for (auto* f : Forms) if (f->Visible) return true; return false; }
    // v7.3 — ada göre form erişimi (main.cpp her formu Name ile kaydeder)
    FormBase* Find(const char* name) {
        if (!name) return nullptr;
        for (auto* f : Forms) if (f->Name && strcmp(f->Name, name) == 0) return f;
        return nullptr;
    }
    void ShowForm(const char* name) { FormBase* f = Find(name); if (f) f->Show(); }   // v7.6: YOK modunda YENİ pencere açar
    void HideForm(const char* name) { FormBase* f = Find(name); if (f) f->Hide(); }
    // v7.4 — TAM kapatma: gizler + tasarım durumuna sıfırlar (TextBox yazısı,
    // CheckBox durumu... silinir; bir daha Show/ShowForm/GotoForm ile açılınca
    // form İLK GÜNKÜ haliyle gelir ve OnLoad yeniden çalışır)
    void CloseForm(const char* name) { FormBase* f = Find(name); if (f) f->Close(); }
    // FORMLAR ARASI GEÇİŞ: diğer tüm formları kapatır, verilen formu açar
    // (WinForms'taki this->Hide(); form2->Show(); ikilisinin tek satırlısı)
    void GotoForm(const char* name) {
        FormBase* f = Find(name); if (!f) return;
        for (auto* o : Forms) if (o != f) o->Hide();
        f->Show();
    }
};
extern App* g_app;

// —— fontlar: fonts/DejaVuSans.ttf (exe yanı/üstleri) — Türkçe destek ------
// v7.7: DLL üretiminde dllmain.cpp bu makroyu KENDİ modülüne bağlar — fontlar
// DLL'İN yanında aranır (enjekte edilen işlemin klasörü DEĞİL). EXE üretiminde
// makro tanımsız kalır → nullptr = exe'nin kendisi (önceki davranış).
#ifndef IMOD_MODULE
#define IMOD_MODULE nullptr
#endif
inline std::string ProbeFontA(const char* rel) {
    char exeDir[MAX_PATH];
    GetModuleFileNameA(IMOD_MODULE, exeDir, MAX_PATH);
    char* slash = strrchr(exeDir, '\\');
    if (slash) *slash = 0;
    const char* affixes[] = { "", "\\..", "\\..\\..", "\\..\\..\\.." };
    for (auto& a : affixes) {
        std::string p = std::string(exeDir) + a + "\\" + rel;
        if (GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES) return p;
    }
    char cwd[MAX_PATH];
    if (GetCurrentDirectoryA(MAX_PATH, cwd)) {
        std::string p = std::string(cwd) + "\\" + rel;
        if (GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES) return p;
    }
    return "";
}
inline void SetupFonts() {
    ImGuiIO& io = ImGui::GetIO();
    static const ImWchar ranges[] = { 0x0020, 0x01FF, 0x2010, 0x205F, 0x2190, 0x21FF, 0 };  // Latin-1 + Ext-A + oklar
    std::string sans = ProbeFontA("fonts\\DejaVuSans.ttf");
    if (!sans.empty()) io.Fonts->AddFontFromFileTTF(sans.c_str(), 17.0f, nullptr, ranges);
    else io.Fonts->AddFontDefault();
    std::string mono = ProbeFontA("fonts\\DejaVuSansMono.ttf");
    if (!mono.empty()) io.FontDefault = io.Fonts->AddFontFromFileTTF(mono.c_str(), 15.0f, nullptr, ranges);
    io.Fonts->Build();
}

// —— tema paletleri (üretilen kod ile aynı isimler) ---------------------------
// v7.6: GÖVDELER de burada (inline). Neden: (1) v7.5'e kadar yalnız bildirim
// vardı → GOD OPS/Midnight/AmmoTan seçilince bağlayıcı "undefined reference"
// verirdi; (2) "Panel: YOK" modunda her form penceresi KENDİ ImGui bağlamını
// açar — tema her bağlamda yeniden uygulanabilir olmalı.
void ApplyGodOpsTheme();
void ApplyMidnightSteelTheme();
void ApplyAmmoTanTheme();

// GOD OPS — fosfor yeşili komuta konsolu
inline void ApplyGodOpsTheme() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 3.0f;
    s.FrameRounding = 2.0f;
    s.GrabRounding = 2.0f;
    s.ScrollbarRounding = 3.0f;
    s.TabRounding = 3.0f;
    s.WindowBorderSize = 1.0f;
    s.FrameBorderSize = 1.0f;
    ImVec4* c = s.Colors;
    c[ImGuiCol_Text]                   = ImVec4(0.80f, 1.00f, 0.80f, 1.00f);
    c[ImGuiCol_TextDisabled]           = ImVec4(0.40f, 0.60f, 0.40f, 1.00f);
    c[ImGuiCol_WindowBg]               = ImVec4(0.030f, 0.060f, 0.040f, 0.96f);
    c[ImGuiCol_ChildBg]                = ImVec4(0.040f, 0.080f, 0.050f, 1.00f);
    c[ImGuiCol_PopupBg]                = ImVec4(0.020f, 0.050f, 0.030f, 0.98f);
    c[ImGuiCol_Border]                 = ImVec4(0.25f, 0.55f, 0.30f, 0.60f);
    c[ImGuiCol_BorderShadow]           = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    c[ImGuiCol_FrameBg]               = ImVec4(0.060f, 0.130f, 0.080f, 1.00f);
    c[ImGuiCol_FrameBgHovered]         = ImVec4(0.100f, 0.200f, 0.120f, 1.00f);
    c[ImGuiCol_FrameBgActive]          = ImVec4(0.140f, 0.280f, 0.160f, 1.00f);
    c[ImGuiCol_TitleBg]                = ImVec4(0.040f, 0.090f, 0.050f, 1.00f);
    c[ImGuiCol_TitleBgActive]          = ImVec4(0.070f, 0.150f, 0.090f, 1.00f);
    c[ImGuiCol_TitleBgCollapsed]       = ImVec4(0.030f, 0.060f, 0.040f, 0.60f);
    c[ImGuiCol_MenuBarBg]              = ImVec4(0.040f, 0.080f, 0.050f, 1.00f);
    c[ImGuiCol_ScrollbarBg]            = ImVec4(0.030f, 0.060f, 0.040f, 0.60f);
    c[ImGuiCol_ScrollbarGrab]          = ImVec4(0.180f, 0.380f, 0.220f, 1.00f);
    c[ImGuiCol_ScrollbarGrabHovered]   = ImVec4(0.240f, 0.480f, 0.280f, 1.00f);
    c[ImGuiCol_ScrollbarGrabActive]    = ImVec4(0.300f, 0.600f, 0.340f, 1.00f);
    c[ImGuiCol_CheckMark]              = ImVec4(0.50f, 1.00f, 0.55f, 1.00f);
    c[ImGuiCol_SliderGrab]             = ImVec4(0.320f, 0.640f, 0.360f, 1.00f);
    c[ImGuiCol_SliderGrabActive]       = ImVec4(0.420f, 0.840f, 0.470f, 1.00f);
    c[ImGuiCol_Button]                 = ImVec4(0.090f, 0.190f, 0.110f, 1.00f);
    c[ImGuiCol_ButtonHovered]           = ImVec4(0.140f, 0.280f, 0.160f, 1.00f);
    c[ImGuiCol_ButtonActive]           = ImVec4(0.200f, 0.400f, 0.230f, 1.00f);
    c[ImGuiCol_Header]                 = ImVec4(0.080f, 0.170f, 0.100f, 1.00f);
    c[ImGuiCol_HeaderHovered]           = ImVec4(0.130f, 0.260f, 0.150f, 1.00f);
    c[ImGuiCol_HeaderActive]           = ImVec4(0.180f, 0.360f, 0.210f, 1.00f);
    c[ImGuiCol_Separator]              = ImVec4(0.25f, 0.55f, 0.30f, 0.50f);
    c[ImGuiCol_SeparatorHovered]       = ImVec4(0.350f, 0.700f, 0.400f, 0.78f);
    c[ImGuiCol_SeparatorActive]         = ImVec4(0.450f, 0.900f, 0.500f, 1.00f);
    c[ImGuiCol_ResizeGrip]              = ImVec4(0.25f, 0.55f, 0.30f, 0.25f);
    c[ImGuiCol_ResizeGripHovered]       = ImVec4(0.350f, 0.700f, 0.400f, 0.67f);
    c[ImGuiCol_ResizeGripActive]        = ImVec4(0.450f, 0.900f, 0.500f, 0.95f);
    c[ImGuiCol_Tab]                     = ImVec4(0.070f, 0.150f, 0.090f, 1.00f);
    c[ImGuiCol_TabHovered]              = ImVec4(0.150f, 0.300f, 0.170f, 1.00f);
    c[ImGuiCol_TabSelected]            = ImVec4(0.110f, 0.230f, 0.130f, 1.00f);
    c[ImGuiCol_TabDimmed]              = ImVec4(0.050f, 0.100f, 0.060f, 1.00f);
    c[ImGuiCol_TabDimmedSelected]      = ImVec4(0.080f, 0.170f, 0.100f, 1.00f);
    c[ImGuiCol_PlotLines]               = ImVec4(0.50f, 1.00f, 0.55f, 1.00f);
    c[ImGuiCol_PlotLinesHovered]        = ImVec4(0.70f, 1.00f, 0.75f, 1.00f);
    c[ImGuiCol_PlotHistogram]           = ImVec4(0.320f, 0.640f, 0.360f, 1.00f);
    c[ImGuiCol_PlotHistogramHovered]    = ImVec4(0.420f, 0.840f, 0.470f, 1.00f);
    c[ImGuiCol_TableHeaderBg]           = ImVec4(0.060f, 0.130f, 0.080f, 1.00f);
    c[ImGuiCol_TableBorderStrong]       = ImVec4(0.25f, 0.55f, 0.30f, 0.50f);
    c[ImGuiCol_TableBorderLight]        = ImVec4(0.20f, 0.45f, 0.25f, 0.30f);
    c[ImGuiCol_TextSelectedBg]          = ImVec4(0.180f, 0.400f, 0.220f, 0.45f);
    c[ImGuiCol_DragDropTarget]          = ImVec4(0.450f, 0.900f, 0.500f, 0.90f);
}
// Midnight Steel — koyu çelik mavi
inline void ApplyMidnightSteelTheme() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 6.0f;
    s.FrameRounding = 4.0f;
    s.GrabRounding = 4.0f;
    s.ScrollbarRounding = 6.0f;
    s.TabRounding = 4.0f;
    s.WindowBorderSize = 1.0f;
    ImVec4* c = s.Colors;
    c[ImGuiCol_Text]                   = ImVec4(0.86f, 0.92f, 1.00f, 1.00f);
    c[ImGuiCol_TextDisabled]           = ImVec4(0.48f, 0.55f, 0.66f, 1.00f);
    c[ImGuiCol_WindowBg]               = ImVec4(0.070f, 0.090f, 0.140f, 0.97f);
    c[ImGuiCol_ChildBg]                = ImVec4(0.090f, 0.110f, 0.170f, 1.00f);
    c[ImGuiCol_PopupBg]                = ImVec4(0.050f, 0.070f, 0.120f, 0.98f);
    c[ImGuiCol_Border]                 = ImVec4(0.30f, 0.38f, 0.55f, 0.60f);
    c[ImGuiCol_FrameBg]               = ImVec4(0.120f, 0.150f, 0.230f, 1.00f);
    c[ImGuiCol_FrameBgHovered]         = ImVec4(0.180f, 0.220f, 0.340f, 1.00f);
    c[ImGuiCol_FrameBgActive]          = ImVec4(0.230f, 0.280f, 0.430f, 1.00f);
    c[ImGuiCol_TitleBg]                = ImVec4(0.080f, 0.100f, 0.160f, 1.00f);
    c[ImGuiCol_TitleBgActive]          = ImVec4(0.130f, 0.160f, 0.250f, 1.00f);
    c[ImGuiCol_MenuBarBg]              = ImVec4(0.090f, 0.110f, 0.170f, 1.00f);
    c[ImGuiCol_CheckMark]              = ImVec4(0.55f, 0.75f, 1.00f, 1.00f);
    c[ImGuiCol_SliderGrab]             = ImVec4(0.45f, 0.60f, 0.95f, 1.00f);
    c[ImGuiCol_SliderGrabActive]       = ImVec4(0.60f, 0.75f, 1.00f, 1.00f);
    c[ImGuiCol_Button]                 = ImVec4(0.150f, 0.185f, 0.290f, 1.00f);
    c[ImGuiCol_ButtonHovered]           = ImVec4(0.220f, 0.270f, 0.420f, 1.00f);
    c[ImGuiCol_ButtonActive]           = ImVec4(0.300f, 0.370f, 0.560f, 1.00f);
    c[ImGuiCol_Header]                 = ImVec4(0.140f, 0.170f, 0.260f, 1.00f);
    c[ImGuiCol_HeaderHovered]           = ImVec4(0.200f, 0.240f, 0.380f, 1.00f);
    c[ImGuiCol_HeaderActive]           = ImVec4(0.260f, 0.310f, 0.480f, 1.00f);
    c[ImGuiCol_Tab]                     = ImVec4(0.120f, 0.150f, 0.240f, 1.00f);
    c[ImGuiCol_TabHovered]              = ImVec4(0.230f, 0.280f, 0.440f, 1.00f);
    c[ImGuiCol_TabSelected]             = ImVec4(0.180f, 0.220f, 0.350f, 1.00f);
    c[ImGuiCol_TabDimmed]              = ImVec4(0.100f, 0.120f, 0.190f, 1.00f);
    c[ImGuiCol_TabDimmedSelected]      = ImVec4(0.140f, 0.170f, 0.270f, 1.00f);
    c[ImGuiCol_PlotLines]               = ImVec4(0.55f, 0.75f, 1.00f, 1.00f);
    c[ImGuiCol_PlotHistogram]           = ImVec4(0.45f, 0.60f, 0.95f, 1.00f);
    c[ImGuiCol_TableHeaderBg]           = ImVec4(0.110f, 0.140f, 0.220f, 1.00f);
    c[ImGuiCol_TextSelectedBg]          = ImVec4(0.260f, 0.320f, 0.500f, 0.45f);
}
// Ammo Tan — askeri haki/kum
inline void ApplyAmmoTanTheme() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 2.0f;
    s.FrameRounding = 2.0f;
    s.GrabRounding = 2.0f;
    s.TabRounding = 2.0f;
    s.FrameBorderSize = 1.0f;
    ImVec4* c = s.Colors;
    c[ImGuiCol_Text]                   = ImVec4(0.88f, 0.84f, 0.74f, 1.00f);
    c[ImGuiCol_TextDisabled]           = ImVec4(0.55f, 0.51f, 0.42f, 1.00f);
    c[ImGuiCol_WindowBg]               = ImVec4(0.130f, 0.120f, 0.090f, 0.97f);
    c[ImGuiCol_ChildBg]                = ImVec4(0.160f, 0.150f, 0.110f, 1.00f);
    c[ImGuiCol_PopupBg]                = ImVec4(0.110f, 0.100f, 0.080f, 0.98f);
    c[ImGuiCol_Border]                 = ImVec4(0.45f, 0.42f, 0.30f, 0.70f);
    c[ImGuiCol_FrameBg]               = ImVec4(0.210f, 0.195f, 0.150f, 1.00f);
    c[ImGuiCol_FrameBgHovered]         = ImVec4(0.280f, 0.260f, 0.200f, 1.00f);
    c[ImGuiCol_FrameBgActive]          = ImVec4(0.350f, 0.325f, 0.250f, 1.00f);
    c[ImGuiCol_TitleBg]                = ImVec4(0.170f, 0.155f, 0.120f, 1.00f);
    c[ImGuiCol_TitleBgActive]          = ImVec4(0.240f, 0.220f, 0.170f, 1.00f);
    c[ImGuiCol_MenuBarBg]              = ImVec4(0.170f, 0.155f, 0.120f, 1.00f);
    c[ImGuiCol_CheckMark]              = ImVec4(0.95f, 0.80f, 0.40f, 1.00f);
    c[ImGuiCol_SliderGrab]             = ImVec4(0.750f, 0.640f, 0.360f, 1.00f);
    c[ImGuiCol_SliderGrabActive]       = ImVec4(0.950f, 0.800f, 0.450f, 1.00f);
    c[ImGuiCol_Button]                 = ImVec4(0.230f, 0.215f, 0.165f, 1.00f);
    c[ImGuiCol_ButtonHovered]           = ImVec4(0.320f, 0.295f, 0.220f, 1.00f);
    c[ImGuiCol_ButtonActive]           = ImVec4(0.430f, 0.395f, 0.290f, 1.00f);
    c[ImGuiCol_Header]                 = ImVec4(0.220f, 0.205f, 0.155f, 1.00f);
    c[ImGuiCol_HeaderHovered]           = ImVec4(0.310f, 0.285f, 0.210f, 1.00f);
    c[ImGuiCol_HeaderActive]           = ImVec4(0.400f, 0.365f, 0.270f, 1.00f);
    c[ImGuiCol_Tab]                     = ImVec4(0.200f, 0.185f, 0.140f, 1.00f);
    c[ImGuiCol_TabHovered]              = ImVec4(0.330f, 0.305f, 0.230f, 1.00f);
    c[ImGuiCol_TabSelected]             = ImVec4(0.270f, 0.250f, 0.185f, 1.00f);
    c[ImGuiCol_TabDimmed]              = ImVec4(0.170f, 0.155f, 0.120f, 1.00f);
    c[ImGuiCol_TabDimmedSelected]      = ImVec4(0.220f, 0.205f, 0.155f, 1.00f);
    c[ImGuiCol_PlotLines]               = ImVec4(0.95f, 0.80f, 0.40f, 1.00f);
    c[ImGuiCol_PlotHistogram]           = ImVec4(0.750f, 0.640f, 0.360f, 1.00f);
    c[ImGuiCol_TableHeaderBg]           = ImVec4(0.190f, 0.175f, 0.135f, 1.00f);
    c[ImGuiCol_TextSelectedBg]          = ImVec4(0.400f, 0.365f, 0.270f, 0.45f);
}

} // namespace IMOD
// v7.4: IGOD → IMOD yeniden adlandırma — eski kodunuz (IGOD::g_app->...)
// arıza vermeden derlenmeye devam etsin diye eski ad takma ad olarak kalır:
namespace IGOD = IMOD;
)IGODSDK";
}

// ---------------------------------------------------------------------------
//  main.cpp üretimi — seçilen backend'e göre
static const char* kBackendMain[] = {
// ---- dx11 (varsayılan) ----
R"MAINDX11(// main.cpp — IMGUI_GOD_SSSTIER üretimi (DirectX 11)
#include "Global.h"
#include "__STARTFORM__.h"
#include "imgui/backends/imgui_impl_win32.h"
#include "imgui/backends/imgui_impl_dx11.h"
#include <d3d11.h>
#include <dxgi.h>   // v7.6: form başına ek takas zinciri (IDXGIFactory)
#include <dxgi.h>   // v7.6: form başına ek takas zinciri (IDXGIFactory)
#include <tchar.h>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

static ID3D11Device* g_dev = nullptr;
static ID3D11DeviceContext* g_ctx = nullptr;
static IDXGISwapChain* g_swap = nullptr;
static ID3D11RenderTargetView* g_rtv = nullptr;
static UINT g_rw = 0, g_rh = 0;
extern LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

static void CreateRTV() {
    ID3D11Texture2D* back = nullptr;
    g_swap->GetBuffer(0, IID_PPV_ARGS(&back));
    if (back) { g_dev->CreateRenderTargetView(back, nullptr, &g_rtv); back->Release(); }
}
static void CleanupRTV() { if (g_rtv) { g_rtv->Release(); g_rtv = nullptr; } }
static bool CreateDevice(HWND hwnd) {
    DXGI_SWAP_CHAIN_DESC scd = {};
    scd.BufferCount = 2;
    scd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.OutputWindow = hwnd;
    scd.SampleDesc.Count = 1;
    scd.Windowed = TRUE;
    scd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    D3D_FEATURE_LEVEL fl;
    const D3D_FEATURE_LEVEL fls[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, fls, 2,
        D3D11_SDK_VERSION, &scd, &g_swap, &g_dev, &fl, &g_ctx);
    if (hr != S_OK)
        hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, fls, 2,
            D3D11_SDK_VERSION, &scd, &g_swap, &g_dev, &fl, &g_ctx);
    if (hr != S_OK) return false;
    CreateRTV();
    return true;
}
static void CleanupDevice() {
    CleanupRTV();
    if (g_swap) { g_swap->Release(); g_swap = nullptr; }
    if (g_ctx) { g_ctx->Release(); g_ctx = nullptr; }
    if (g_dev) { g_dev->Release(); g_dev = nullptr; }
}
// v7.6 "Panel: YOK" — HER FORM KENDİ ÇERÇEVESİZ PENCERESİNDE:
//   ShowForm("Form2") → Form2 YENİ bir masaüstü penceresi olarak açılır
//   (Form1 açık kalır — iki ayrı pencere, boyutlar KARIŞMAZ). Her form
//   penceresi: WS_POPUP (çerçeve yok) + kendi takas zinciri/cihazı + kendi
//   ImGui bağlamı. ImGui başlık çubuğu pencereyi TAŞIR (WM_NCHITTEST →
//   HTCAPTION), kenarlardan boyutlanır, ImGui'nin KÜÇÜK standart X düğmesi
//   formu TAM kapatır (CloseForm — durum sıfırlanır). Tüm formlar kapanınca
//   uygulama biter. "Panel: VAR" (varsayılan) → tek 'IMOD — Uygulama' konak
//   penceresi (klasik mod — bu hiçbir şey aktif değil).
static const wchar_t* g_wcName = L"IMODApp";
static HINSTANCE g_hInst = nullptr;

static bool g_ownWin = __OWNWINDOW__;   // true = "Panel: YOK" (formlar kendi penceresinde)
struct FormHost {
    IMOD::FormBase* form = nullptr;
    HWND hwnd = nullptr;
    DWORD style = 0;
    IDXGISwapChain* swap = nullptr;          // bu pencerenin takas zinciri
    ID3D11RenderTargetView* rtv = nullptr;
    ImGuiContext* ctx = nullptr;             // bu formun ImGui bağlamı
    UINT rw = 0, rh = 0;                     // bekleyen yeniden boyutlandırma
    int titleBarH = 29;                      // WM_NCHITTEST sürükleme şeridi
    bool dying = false;   // v7.7: pencere kapanıyor — WndProc ImGui'e dokunmaz
};
static void HostCreateRTV(FormHost& h) {
    ID3D11Texture2D* back = nullptr;
    if (h.swap) h.swap->GetBuffer(0, IID_PPV_ARGS(&back));
    if (back) { g_dev->CreateRenderTargetView(back, nullptr, &h.rtv); back->Release(); }
}
static void HostCleanupRTV(FormHost& h) { if (h.rtv) { h.rtv->Release(); h.rtv = nullptr; } }

static std::vector<FormHost*> g_hosts;
static FormHost* HostByHwnd(HWND h) { for (auto* p : g_hosts) if (p->hwnd == h) return p; return nullptr; }
static FormHost* HostByForm(IMOD::FormBase* f) { for (auto* p : g_hosts) if (p->form == f) return p; return nullptr; }

static std::wstring HostUtf8ToWide(const char* s) {
    std::wstring o; if (!s) return o;
    while (*s) {
        unsigned char c = (unsigned char)*s++;
        unsigned cp = c; int extra = 0;
        if (c >= 0xF0) { cp = c & 0x07; extra = 3; }
        else if (c >= 0xE0) { cp = c & 0x0F; extra = 2; }
        else if (c >= 0xC0) { cp = c & 0x1F; extra = 1; }
        for (int i = 0; i < extra && *s; i++) { cp = (cp << 6) | ((unsigned char)*s++ & 0x3F); }
        if (cp < 0x10000) o += (wchar_t)cp;
        else { cp -= 0x10000; o += (wchar_t)(0xD800 + (cp >> 10)); o += (wchar_t)(0xDC00 + (cp & 0x3FF)); }
    }
    return o;
}

// v7.6 — çerçevesiz hit-test (form penceresi başına): ImGui başlık şeridi =
// taşıma (HTCAPTION), kenarlar = boyutlandırma, sağ-üst köşe (ImGui'nin küçük
// X düğmesi) = istemci — tıklama ImGui'e gitsin.
static LRESULT NcHitTest(HWND hWnd, LPARAM lParam) {
    FormHost* h = HostByHwnd(hWnd);
    int tbh = h ? h->titleBarH : 29;
    POINT pt = { (SHORT)LOWORD(lParam), (SHORT)HIWORD(lParam) };
    ScreenToClient(hWnd, &pt);
    RECT rc; GetClientRect(hWnd, &rc);
    if (pt.x < rc.left || pt.x >= rc.right || pt.y < rc.top || pt.y >= rc.bottom)
        return HTNOWHERE;
    if (pt.x >= rc.right - 36 && pt.x < rc.right - 4 && pt.y >= 3 && pt.y < tbh - 4)
        return HTCLIENT;                    // X (kapat) düğmesi alanı → ImGui
    const int E = 6, G = 20;                // kenar kalınlığı / sağ-alt tutamağı
    if (pt.x >= rc.right - G && pt.y >= rc.bottom - G) return HTBOTTOMRIGHT;
    bool l = pt.x < rc.left + E, r = pt.x >= rc.right - E;
    bool t = pt.y < rc.top + E,  b = pt.y >= rc.bottom - E;
    if (l || r || t || b) {
        if (t && l) return HTTOPLEFT;
        if (t && r) return HTTOPRIGHT;
        if (b && l) return HTBOTTOMLEFT;
        if (b && r) return HTBOTTOMRIGHT;
        if (t) return HTTOP;
        if (b) return HTBOTTOM;
        return l ? HTLEFT : HTRIGHT;
    }
    if (pt.y < tbh) return HTCAPTION;       // ImGui başlık şeridi → pencereyi TAŞI
    return HTCLIENT;
}
// form penceresi oluştur (form ilk kez görünür olduğunda) — pencere + cihaz
// nesneleri + ImGui bağlamı (fontlar/tema bağlam başına uygulanır)
static FormHost* HostEnsure(IMOD::FormBase* f) {
    FormHost* e = HostByForm(f);
    if (e) return e;
    if (!g_dev || !g_ctx) return nullptr;
    FormHost* h = new FormHost();
    h->form = f;
    h->style = WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX;
    int w = f->DesignW > 0 ? f->DesignW : 430;
    int ht = f->DesignH > 0 ? f->DesignH : 460;
    RECT wr = { 0, 0, w, ht };
    AdjustWindowRect(&wr, h->style, FALSE);
    int ww = wr.right - wr.left, wh = wr.bottom - wr.top;
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    int idx = (int)g_hosts.size();
    int x = (sw - ww) / 2, y = (sh - wh) / 2;                            // ilk form: ortala
    if (idx > 0) { x = 60 + (idx % 12) * 36; y = 60 + (idx % 12) * 36; } // sonrakiler: basamaklı
    if (x < 0) x = 0; if (y < 0) y = 0;
    const char* t8 = (f->Title && *f->Title) ? f->Title : f->Name;
    h->hwnd = CreateWindowExW(WS_EX_APPWINDOW, g_wcName, HostUtf8ToWide(t8).c_str(), h->style,
                              x, y, ww, wh, nullptr, nullptr, g_hInst, nullptr);
    if (!h->hwnd) { delete h; return nullptr; }
    // takas zinciri: PAYLAŞILAN D3D cihazı üzerinde ek zincir (aynı fabrika)
    DXGI_SWAP_CHAIN_DESC scd = {};
    scd.BufferCount = 2;
    scd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.OutputWindow = h->hwnd;
    scd.SampleDesc.Count = 1;
    scd.Windowed = TRUE;
    scd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    IDXGIDevice* dxgiDev = nullptr; IDXGIAdapter* ad = nullptr; IDXGIFactory* fac = nullptr;
    bool ok = false;
    if (SUCCEEDED(g_dev->QueryInterface(IID_PPV_ARGS(&dxgiDev))) &&
        SUCCEEDED(dxgiDev->GetAdapter(&ad)) &&
        SUCCEEDED(ad->GetParent(IID_PPV_ARGS(&fac))))
        ok = SUCCEEDED(fac->CreateSwapChain(g_dev, &scd, &h->swap));
    if (dxgiDev) dxgiDev->Release();
    if (ad) ad->Release();
    if (fac) fac->Release();
    if (!ok || !h->swap) { DestroyWindow(h->hwnd); delete h; return nullptr; }
    HostCreateRTV(*h);
    h->ctx = ImGui::CreateContext();
    ImGui::SetCurrentContext(h->ctx);
    IMOD::SetupFonts();                     // fonts/DejaVu*.ttf — bağlam başına
    ImGuiIO& hio = ImGui::GetIO(); (void)hio;
    hio.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    hio.IniFilename = nullptr;              // imgui.ini YOK → TASARIM boyutu
    __THEMECALL__
    ImGui_ImplWin32_Init(h->hwnd);
    ImGui_ImplDX11_Init(g_dev, g_ctx);
    g_hosts.push_back(h);
    ShowWindow(h->hwnd, SW_SHOW);
    UpdateWindow(h->hwnd);
    return h;
}LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    // v7.6: her form penceresi KENDİ ImGui bağlamına konuşur — işlemden SONRA
    // önceki bağlam geri yüklenir (mesaj pompası herhangi bir bağlamdayken
    // senkron mesaj gelebilir; bağlam sızmasın diye kaydet/geri-yükle)
    FormHost* hh = HostByHwnd(hWnd);
    // v7.7 KAPATMA ÇÖKÜŞÜ DÜZELTMESİ: pencere kapanırken (dying) ImGui
    // işleyicisine ASLA girme — bağlam yok edildikten sonra gelen mesajlar
    // SERBEST belleği okur (imgui_impl_win32.cpp:641 okuma ihlali bd=0x..F7).
    ImGuiContext* _prevCtx = nullptr;
    bool _skip = (hh && hh->dying);
    if (!_skip && hh && hh->ctx) { _prevCtx = ImGui::GetCurrentContext(); ImGui::SetCurrentContext(hh->ctx); }
    bool _handled = !_skip && ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam) != 0;
    if (_prevCtx) ImGui::SetCurrentContext(_prevCtx);
    if (_handled) return true;
    switch (msg) {
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED) return 0;
        if (hh) { hh->rw = LOWORD(lParam); hh->rh = HIWORD(lParam); }
        else { g_rw = LOWORD(lParam); g_rh = HIWORD(lParam); }
        return 0;
    case WM_GETMINMAXINFO:                  // v7.6: form penceresi aşırı küçülmesin
        if (hh) { MINMAXINFO* mmi = (MINMAXINFO*)lParam; mmi->ptMinTrackSize.x = 140; mmi->ptMinTrackSize.y = 100; return 0; }
        break;
    case WM_CLOSE:                          // v7.6: formu kapatmak = O formu TAM kapatmak
        if (hh && hh->form) { hh->form->Close(); return 0; }
        break;                              // konak pencere → varsayılan akış
    case WM_NCHITTEST:                      // v7.6 "Panel: YOK": çerçevesiz sürükle/boyutlandır
        if (g_ownWin && hh) return NcHitTest(hWnd, lParam);
        break;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU) return 0;
        break;
    case WM_DESTROY:
        if (!g_ownWin || !hh) PostQuitMessage(0);   // konak yok edildi → çıkış
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}
IMOD::App* IMOD::g_app = nullptr;   // Global.h extern tanımı (file scope)
static HWND g_mainHwnd = nullptr;
static ImGuiContext* g_mainCtx = nullptr;   // konak pencerenin ImGui bağlamı (Panel:YOK'ta gizli)

// v7.6 "Panel: YOK": App::Frame bu işlevi çağırır — form KENDİ penceresinde
// çizilir (pencere yoksa açılır). OnLoad/Timer'lar da DOĞRU ImGui bağlamı
// aktifken burada çalışır.
static void HostFrameCB(IMOD::FormBase* f, float dt) {
    FormHost* h = HostEnsure(f);
    if (!h) return;
    ImGui::SetCurrentContext(h->ctx);
    if (h->rw != 0 || h->rh != 0) {         // pencere boyutlandı → arabellekler
        ImGui_ImplDX11_InvalidateDeviceObjects();
        HostCleanupRTV(*h);
        h->swap->ResizeBuffers(0, h->rw, h->rh, DXGI_FORMAT_UNKNOWN, 0);
        h->rw = h->rh = 0;
        HostCreateRTV(*h);
    }

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    if (!f->Loaded) { f->OnLoad(); f->Loaded = true; }
    f->TickTimers(dt);
    f->Render();
    h->titleBarH = (int)(ImGui::GetStyle().FramePadding.y * 2.0f + ImGui::GetFontSize()) + 1;
    ImGui::Render();
    const float clear[] = { 0.08f, 0.09f, 0.12f, 1.00f };
    g_ctx->OMSetRenderTargets(1, &h->rtv, nullptr);
    g_ctx->ClearRenderTargetView(h->rtv, clear);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    h->swap->Present(1, 0);

}
int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int) {
    WNDCLASSEXW wc = { sizeof(wc), CS_CLASSDC, WndProc, 0L, 0L, hInst, nullptr, nullptr, nullptr, nullptr, L"IMODApp", nullptr };
    RegisterClassExW(&wc);
    // v7.5 pencere modu:
    //   "Panel: VAR" → 'IMOD — Uygulama' KONAK penceresi (1280x800, çerçeveli —
    //                   formlar panel İÇİNDE yüzen ImGui pencereleridir)
    //   "Panel: YOK" → çerçeve YOK (WS_POPUP): açılış formunun ImGui başlık
    //                   çubuğu pencerenin kendisidir; istemci alanı = TASARIM
    //                   boyutu. Masaüstünde serbest taşınır/boyutlanır.
    const DWORD winStyle = g_ownWin ? (DWORD)(WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX)
                                    : (DWORD)WS_OVERLAPPEDWINDOW;
    RECT appRect = { 0, 0, __APPW__, __APPH__ };
    AdjustWindowRect(&appRect, winStyle, FALSE);
    HWND hwnd = CreateWindowExW(g_ownWin ? WS_EX_APPWINDOW : 0L, wc.lpszClassName, L"IMOD — Uygulama", winStyle,
        100, 100, appRect.right - appRect.left, appRect.bottom - appRect.top, nullptr, nullptr, wc.hInstance, nullptr);
    g_mainHwnd = hwnd;
    if (!CreateDevice(hwnd)) { MessageBoxW(hwnd, L"D3D11 cihazı oluşturulamadı.", L"Hata", MB_OK | MB_ICONERROR); return 1; }
    if (!g_ownWin) { ShowWindow(hwnd, SW_SHOWDEFAULT); UpdateWindow(hwnd); }   // v7.6: Panel:YOK → konak GİZLİ kalır

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    g_mainCtx = ImGui::GetCurrentContext();   // v7.6: konak bağlamı (formlarınki ayrı)
    IMOD::SetupFonts();   // fonts/DejaVu*.ttf — Türkçe karakter desteği
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;   // v7.4: imgui.ini YOK → her açılışta TASARIM boyutu (WYSIWYG)
    __THEMECALL__
    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_dev, g_ctx);

    IMOD::App app;
    IMOD::g_app = &app;
    app.HostFrame = g_ownWin ? HostFrameCB : nullptr;   // v7.6: her form KENDİ penceresinde çizilir
    __STARTFORM__ __STARTVAR__;                   // açılış formu (editörde işaretlenen)
    __STARTVAR__.Name = "__STARTFORM__";         // GotoForm/ShowForm ada göre bulur
    __STARTVAR__.DesignW = __STARTW__;            // tasarım boyutu (Panel:YOK pencere boyutu)
    __STARTVAR__.DesignH = __STARTH__;
    __STARTVAR__.Title = u8"__STARTTITLE__";      // Panel:YOK → görev çubuğu başlığı (ImGui başlığı da bu)
    app.Register(&__STARTVAR__);
    __STARTVAR__.Show();

    bool done = false;
    while (!done) {
        MSG msg;
        while (PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg); DispatchMessage(&msg);
            if (msg.message == WM_QUIT) done = true;
        }
        if (done) break;
        // v7.6 DÜZELTME: mesaj pompası (form pencereleri) ImGui bağlamını
        // değiştirmiş olabilir — ana pencerenin bağlamını HER KARE yeniden kur
        if (g_ownWin) ImGui::SetCurrentContext(g_mainCtx);
        if (g_rw != 0 && g_rh != 0) {
            ImGui_ImplDX11_InvalidateDeviceObjects();
            CleanupRTV();
            g_swap->ResizeBuffers(0, g_rw, g_rh, DXGI_FORMAT_UNKNOWN, 0);
            g_rw = g_rh = 0;
            CreateRTV();
        }
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        if (!app.AnyVisible()) PostQuitMessage(0);
        app.Frame(io.DeltaTime);
        // v7.6 "Panel: YOK": gizlenen formların pencereleri de gizlensin
        // (HideForm/GotoForm/CloseForm + X düğmesi pencereye burada yansır) ve
        // ANA ImGui bağlamına dön (formlar kendi bağlamlarına geçmiş olabilir)
        if (g_ownWin) {
            for (auto* hh : g_hosts)
                if (!hh->form->Visible && IsWindowVisible(hh->hwnd)) ShowWindow(hh->hwnd, SW_HIDE);
            ImGui::SetCurrentContext(g_mainCtx);
        }
        ImGui::Render();
        const float clear[] = { 0.08f, 0.09f, 0.12f, 1.00f };
        g_ctx->OMSetRenderTargets(1, &g_rtv, nullptr);
        g_ctx->ClearRenderTargetView(g_rtv, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_swap->Present(1, 0);
    }
    // v7.7 KAPATMA ÇÖKÜŞÜ DÜZELTMESİ: pencereyi ÖNCE yok et, ImGui bağlamını
    // SONRA kapat. (v7.6'da sıra tersti: DestroyContext'ten SONRA DestroyWindow
    // mesaj gönderiyor → serbest bağlam okunuyordu → okuma erişimi ihlali.)
    if (g_ownWin) {
        for (auto* hh : g_hosts) hh->dying = true;          // WndProc: ImGui'e dokunma
        for (auto* hh : g_hosts) {
            if (hh->hwnd) { DestroyWindow(hh->hwnd); hh->hwnd = nullptr; }   // 1) PENCERE
            HostCleanupRTV(*hh);
            if (hh->swap) { hh->swap->Release(); hh->swap = nullptr; }
            ImGui::SetCurrentContext(hh->ctx);                                // 2) IMGUI BAĞLAMI
            ImGui_ImplDX11_Shutdown();
            ImGui_ImplWin32_Shutdown();
            ImGui::DestroyContext(hh->ctx);
            delete hh;
        }
        g_hosts.clear();
        ImGui::SetCurrentContext(g_mainCtx);
    }
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    CleanupDevice();
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    return 0;
}
)MAINDX11",
// ---- dx9 ----
R"MAINDX9(// main.cpp — IMGUI_GOD_SSSTIER üretimi (DirectX 9)
#include "Global.h"
#include "__STARTFORM__.h"
#include "imgui/backends/imgui_impl_win32.h"
#include "imgui/backends/imgui_impl_dx9.h"
#include <d3d9.h>
#pragma comment(lib, "d3d9.lib")

static LPDIRECT3D9 g_d3d = nullptr;
static LPDIRECT3DDEVICE9 g_dev = nullptr;
static D3DPRESENT_PARAMETERS g_pp = {};
extern LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

static bool CreateDeviceD3D(HWND hwnd) {
    if ((g_d3d = Direct3DCreate9(D3D_SDK_VERSION)) == nullptr) return false;
    ZeroMemory(&g_pp, sizeof g_pp);
    g_pp.Windowed = TRUE;
    g_pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    g_pp.BackBufferFormat = D3DFMT_UNKNOWN;
    g_pp.EnableAutoDepthStencil = TRUE;
    g_pp.AutoDepthStencilFormat = D3DFMT_D16;
    g_pp.PresentationInterval = D3DPRESENT_INTERVAL_ONE;
    if (g_d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, hwnd, D3DCREATE_HARDWARE_VERTEXPROCESSING, &g_pp, &g_dev) < 0)
        if (g_d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_REF, hwnd, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &g_pp, &g_dev) < 0)
            return false;
    return true;
}
static void CleanupDevice() {
    if (g_dev) { g_dev->Release(); g_dev = nullptr; }
    if (g_d3d) { g_d3d->Release(); g_d3d = nullptr; }
}
static void ResetDevice() {
    ImGui_ImplDX9_InvalidateDeviceObjects();
    if (g_dev->Reset(&g_pp) == D3DERR_INVALIDCALL) IM_ASSERT(0);
    ImGui_ImplDX9_CreateDeviceObjects();
}
// v7.6 "Panel: YOK" — HER FORM KENDİ ÇERÇEVESİZ PENCERESİNDE:
//   ShowForm("Form2") → Form2 YENİ bir masaüstü penceresi olarak açılır
//   (Form1 açık kalır — iki ayrı pencere, boyutlar KARIŞMAZ). Her form
//   penceresi: WS_POPUP (çerçeve yok) + kendi takas zinciri/cihazı + kendi
//   ImGui bağlamı. ImGui başlık çubuğu pencereyi TAŞIR (WM_NCHITTEST →
//   HTCAPTION), kenarlardan boyutlanır, ImGui'nin KÜÇÜK standart X düğmesi
//   formu TAM kapatır (CloseForm — durum sıfırlanır). Tüm formlar kapanınca
//   uygulama biter. "Panel: VAR" (varsayılan) → tek 'IMOD — Uygulama' konak
//   penceresi (klasik mod — bu hiçbir şey aktif değil).
static const wchar_t* g_wcName = L"IMODApp";
static HINSTANCE g_hInst = nullptr;

static bool g_ownWin = __OWNWINDOW__;   // true = "Panel: YOK" (formlar kendi penceresinde)
struct FormHost {
    IMOD::FormBase* form = nullptr;
    HWND hwnd = nullptr;
    DWORD style = 0;
    LPDIRECT3DDEVICE9 dev = nullptr;         // bu pencerenin D3D9 cihazı
    D3DPRESENT_PARAMETERS pp = {};
    ImGuiContext* ctx = nullptr;
    UINT rw = 0, rh = 0;
    int titleBarH = 29;
    bool dying = false;   // v7.7: pencere kapanıyor — WndProc ImGui'e dokunmaz
};

static std::vector<FormHost*> g_hosts;
static FormHost* HostByHwnd(HWND h) { for (auto* p : g_hosts) if (p->hwnd == h) return p; return nullptr; }
static FormHost* HostByForm(IMOD::FormBase* f) { for (auto* p : g_hosts) if (p->form == f) return p; return nullptr; }

static std::wstring HostUtf8ToWide(const char* s) {
    std::wstring o; if (!s) return o;
    while (*s) {
        unsigned char c = (unsigned char)*s++;
        unsigned cp = c; int extra = 0;
        if (c >= 0xF0) { cp = c & 0x07; extra = 3; }
        else if (c >= 0xE0) { cp = c & 0x0F; extra = 2; }
        else if (c >= 0xC0) { cp = c & 0x1F; extra = 1; }
        for (int i = 0; i < extra && *s; i++) { cp = (cp << 6) | ((unsigned char)*s++ & 0x3F); }
        if (cp < 0x10000) o += (wchar_t)cp;
        else { cp -= 0x10000; o += (wchar_t)(0xD800 + (cp >> 10)); o += (wchar_t)(0xDC00 + (cp & 0x3FF)); }
    }
    return o;
}

// v7.6 — çerçevesiz hit-test (form penceresi başına): ImGui başlık şeridi =
// taşıma (HTCAPTION), kenarlar = boyutlandırma, sağ-üst köşe (ImGui'nin küçük
// X düğmesi) = istemci — tıklama ImGui'e gitsin.
static LRESULT NcHitTest(HWND hWnd, LPARAM lParam) {
    FormHost* h = HostByHwnd(hWnd);
    int tbh = h ? h->titleBarH : 29;
    POINT pt = { (SHORT)LOWORD(lParam), (SHORT)HIWORD(lParam) };
    ScreenToClient(hWnd, &pt);
    RECT rc; GetClientRect(hWnd, &rc);
    if (pt.x < rc.left || pt.x >= rc.right || pt.y < rc.top || pt.y >= rc.bottom)
        return HTNOWHERE;
    if (pt.x >= rc.right - 36 && pt.x < rc.right - 4 && pt.y >= 3 && pt.y < tbh - 4)
        return HTCLIENT;                    // X (kapat) düğmesi alanı → ImGui
    const int E = 6, G = 20;                // kenar kalınlığı / sağ-alt tutamağı
    if (pt.x >= rc.right - G && pt.y >= rc.bottom - G) return HTBOTTOMRIGHT;
    bool l = pt.x < rc.left + E, r = pt.x >= rc.right - E;
    bool t = pt.y < rc.top + E,  b = pt.y >= rc.bottom - E;
    if (l || r || t || b) {
        if (t && l) return HTTOPLEFT;
        if (t && r) return HTTOPRIGHT;
        if (b && l) return HTBOTTOMLEFT;
        if (b && r) return HTBOTTOMRIGHT;
        if (t) return HTTOP;
        if (b) return HTBOTTOM;
        return l ? HTLEFT : HTRIGHT;
    }
    if (pt.y < tbh) return HTCAPTION;       // ImGui başlık şeridi → pencereyi TAŞI
    return HTCLIENT;
}
// form penceresi oluştur (form ilk kez görünür olduğunda) — pencere + cihaz
// nesneleri + ImGui bağlamı (fontlar/tema bağlam başına uygulanır)
static FormHost* HostEnsure(IMOD::FormBase* f) {
    FormHost* e = HostByForm(f);
    if (e) return e;
    if (!g_d3d) return nullptr;
    FormHost* h = new FormHost();
    h->form = f;
    h->style = WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX;
    int w = f->DesignW > 0 ? f->DesignW : 430;
    int ht = f->DesignH > 0 ? f->DesignH : 460;
    RECT wr = { 0, 0, w, ht };
    AdjustWindowRect(&wr, h->style, FALSE);
    int ww = wr.right - wr.left, wh = wr.bottom - wr.top;
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    int idx = (int)g_hosts.size();
    int x = (sw - ww) / 2, y = (sh - wh) / 2;                            // ilk form: ortala
    if (idx > 0) { x = 60 + (idx % 12) * 36; y = 60 + (idx % 12) * 36; } // sonrakiler: basamaklı
    if (x < 0) x = 0; if (y < 0) y = 0;
    const char* t8 = (f->Title && *f->Title) ? f->Title : f->Name;
    h->hwnd = CreateWindowExW(WS_EX_APPWINDOW, g_wcName, HostUtf8ToWide(t8).c_str(), h->style,
                              x, y, ww, wh, nullptr, nullptr, g_hInst, nullptr);
    if (!h->hwnd) { delete h; return nullptr; }
    // bu pencereye özgü D3D9 cihazı (her form penceresi kendi cihazıyla çizer)
    ZeroMemory(&h->pp, sizeof h->pp);
    h->pp.Windowed = TRUE;
    h->pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    h->pp.BackBufferFormat = D3DFMT_UNKNOWN;
    h->pp.EnableAutoDepthStencil = TRUE;
    h->pp.AutoDepthStencilFormat = D3DFMT_D16;
    h->pp.PresentationInterval = D3DPRESENT_INTERVAL_ONE;
    HRESULT hr = g_d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, h->hwnd,
                                     D3DCREATE_HARDWARE_VERTEXPROCESSING, &h->pp, &h->dev);
    if (hr < 0)
        hr = g_d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, h->hwnd,
                                 D3DCREATE_SOFTWARE_VERTEXPROCESSING, &h->pp, &h->dev);
    if (hr < 0) { DestroyWindow(h->hwnd); delete h; return nullptr; }
    h->ctx = ImGui::CreateContext();
    ImGui::SetCurrentContext(h->ctx);
    IMOD::SetupFonts();                     // fonts/DejaVu*.ttf — bağlam başına
    ImGuiIO& hio = ImGui::GetIO(); (void)hio;
    hio.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    hio.IniFilename = nullptr;              // imgui.ini YOK → TASARIM boyutu
    __THEMECALL__
    ImGui_ImplWin32_Init(h->hwnd);
    ImGui_ImplDX9_Init(h->dev);
    g_hosts.push_back(h);
    ShowWindow(h->hwnd, SW_SHOW);
    UpdateWindow(h->hwnd);
    return h;
}LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    // v7.6: her form penceresi KENDİ ImGui bağlamına konuşur — işlemden SONRA
    // önceki bağlam geri yüklenir (mesaj pompası herhangi bir bağlamdayken
    // senkron mesaj gelebilir; bağlam sızmasın diye kaydet/geri-yükle)
    FormHost* hh = HostByHwnd(hWnd);
    // v7.7 KAPATMA ÇÖKÜŞÜ DÜZELTMESİ: pencere kapanırken (dying) ImGui
    // işleyicisine ASLA girme — bağlam yok edildikten sonra gelen mesajlar
    // SERBEST belleği okur (imgui_impl_win32.cpp:641 okuma ihlali bd=0x..F7).
    ImGuiContext* _prevCtx = nullptr;
    bool _skip = (hh && hh->dying);
    if (!_skip && hh && hh->ctx) { _prevCtx = ImGui::GetCurrentContext(); ImGui::SetCurrentContext(hh->ctx); }
    bool _handled = !_skip && ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam) != 0;
    if (_prevCtx) ImGui::SetCurrentContext(_prevCtx);
    if (_handled) return true;
    switch (msg) {
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED) return 0;
        if (hh) { hh->rw = LOWORD(lParam); hh->rh = HIWORD(lParam); }
        else ResetDevice();
        return 0;
    case WM_GETMINMAXINFO:                  // v7.6: form penceresi aşırı küçülmesin
        if (hh) { MINMAXINFO* mmi = (MINMAXINFO*)lParam; mmi->ptMinTrackSize.x = 140; mmi->ptMinTrackSize.y = 100; return 0; }
        break;
    case WM_CLOSE:                          // v7.6: formu kapatmak = O formu TAM kapatmak
        if (hh && hh->form) { hh->form->Close(); return 0; }
        break;                              // konak pencere → varsayılan akış
    case WM_NCHITTEST:                      // v7.6 "Panel: YOK": çerçevesiz sürükle/boyutlandır
        if (g_ownWin && hh) return NcHitTest(hWnd, lParam);
        break;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU) return 0;
        break;
    case WM_DESTROY:
        if (!g_ownWin || !hh) PostQuitMessage(0);   // konak yok edildi → çıkış
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}
IMOD::App* IMOD::g_app = nullptr;   // Global.h extern tanımı (file scope)
static HWND g_mainHwnd = nullptr;
static ImGuiContext* g_mainCtx = nullptr;   // konak pencerenin ImGui bağlamı (Panel:YOK'ta gizli)

// v7.6 "Panel: YOK": App::Frame bu işlevi çağırır — form KENDİ penceresinde
// çizilir (pencere yoksa açılır). OnLoad/Timer'lar da DOĞRU ImGui bağlamı
// aktifken burada çalışır.
static void HostFrameCB(IMOD::FormBase* f, float dt) {
    FormHost* h = HostEnsure(f);
    if (!h) return;
    ImGui::SetCurrentContext(h->ctx);
    if (h->rw != 0 || h->rh != 0) {         // pencere boyutlandı → cihaz resetle
        ImGui_ImplDX9_InvalidateDeviceObjects();
        HRESULT hr = h->dev->Reset(&h->pp);
        h->rw = h->rh = 0;
        if (hr < 0) return;                  // sıradaki karede yeniden denenir
        ImGui_ImplDX9_CreateDeviceObjects();
    }

    ImGui_ImplDX9_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    if (!f->Loaded) { f->OnLoad(); f->Loaded = true; }
    f->TickTimers(dt);
    f->Render();
    h->titleBarH = (int)(ImGui::GetStyle().FramePadding.y * 2.0f + ImGui::GetFontSize()) + 1;
    ImGui::Render();
    h->dev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, D3DCOLOR_XRGB(20, 23, 31), 1.0f, 0);
    h->dev->BeginScene();
    ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
    h->dev->EndScene();
    h->dev->Present(nullptr, nullptr, nullptr, nullptr);

}
int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int) {
    WNDCLASSEXW wc = { sizeof(wc), CS_CLASSDC, WndProc, 0L, 0L, hInst, nullptr, nullptr, nullptr, nullptr, L"IMODApp", nullptr };
    RegisterClassExW(&wc);
    // v7.5 pencere modu:
    //   "Panel: VAR" → 'IMOD — Uygulama' KONAK penceresi (1280x800, çerçeveli —
    //                   formlar panel İÇİNDE yüzen ImGui pencereleridir)
    //   "Panel: YOK" → çerçeve YOK (WS_POPUP): açılış formunun ImGui başlık
    //                   çubuğu pencerenin kendisidir; istemci alanı = TASARIM
    //                   boyutu. Masaüstünde serbest taşınır/boyutlanır.
    const DWORD winStyle = g_ownWin ? (DWORD)(WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX)
                                    : (DWORD)WS_OVERLAPPEDWINDOW;
    RECT appRect = { 0, 0, __APPW__, __APPH__ };
    AdjustWindowRect(&appRect, winStyle, FALSE);
    HWND hwnd = CreateWindowExW(g_ownWin ? WS_EX_APPWINDOW : 0L, wc.lpszClassName, L"IMOD — Uygulama", winStyle,
        100, 100, appRect.right - appRect.left, appRect.bottom - appRect.top, nullptr, nullptr, wc.hInstance, nullptr);
    g_mainHwnd = hwnd;
    if (!CreateDeviceD3D(hwnd)) { MessageBoxW(hwnd, L"D3D9 cihazı oluşturulamadı.", L"Hata", MB_OK | MB_ICONERROR); return 1; }
    if (!g_ownWin) { ShowWindow(hwnd, SW_SHOWDEFAULT); UpdateWindow(hwnd); }   // v7.6: Panel:YOK → konak GİZLİ kalır

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    g_mainCtx = ImGui::GetCurrentContext();   // v7.6: konak bağlamı (formlarınki ayrı)
    IMOD::SetupFonts();   // fonts/DejaVu*.ttf — Türkçe karakter desteği
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;   // v7.4: imgui.ini YOK → her açılışta TASARIM boyutu (WYSIWYG)
    __THEMECALL__
    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX9_Init(g_dev);

    IMOD::App app;
    IMOD::g_app = &app;
    app.HostFrame = g_ownWin ? HostFrameCB : nullptr;   // v7.6: her form KENDİ penceresinde çizilir
    __STARTFORM__ __STARTVAR__;                   // açılış formu (editörde işaretlenen)
    __STARTVAR__.Name = "__STARTFORM__";         // GotoForm/ShowForm ada göre bulur
    __STARTVAR__.DesignW = __STARTW__;            // tasarım boyutu (Panel:YOK pencere boyutu)
    __STARTVAR__.DesignH = __STARTH__;
    __STARTVAR__.Title = u8"__STARTTITLE__";      // Panel:YOK → görev çubuğu başlığı (ImGui başlığı da bu)
    app.Register(&__STARTVAR__);
    __STARTVAR__.Show();

    bool done = false;
    while (!done) {
        MSG msg;
        while (PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg); DispatchMessage(&msg);
            if (msg.message == WM_QUIT) done = true;
        }
        if (done) break;
        if (g_ownWin) ImGui::SetCurrentContext(g_mainCtx);   // v7.6: bağlam sızmasını önle
        ImGui_ImplDX9_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        if (!app.AnyVisible()) PostQuitMessage(0);
        app.Frame(io.DeltaTime);
        // v7.6 "Panel: YOK": gizlenen formların pencereleri de gizlensin
        // (HideForm/GotoForm/CloseForm + X düğmesi pencereye burada yansır) ve
        // ANA ImGui bağlamına dön (formlar kendi bağlamlarına geçmiş olabilir)
        if (g_ownWin) {
            for (auto* hh : g_hosts)
                if (!hh->form->Visible && IsWindowVisible(hh->hwnd)) ShowWindow(hh->hwnd, SW_HIDE);
            ImGui::SetCurrentContext(g_mainCtx);
        }
        ImGui::Render();
        ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
        g_dev->Present(nullptr, nullptr, nullptr, nullptr);
    }
    // v7.7 KAPATMA ÇÖKÜŞÜ DÜZELTMESİ: pencereyi ÖNCE yok et, ImGui bağlamını
    // SONRA kapat (v7.6 ters sıra → imgui_impl_win32.cpp:641 okuma ihlali).
    if (g_ownWin) {
        for (auto* hh : g_hosts) hh->dying = true;          // WndProc: ImGui'e dokunma
        for (auto* hh : g_hosts) {
            if (hh->hwnd) { DestroyWindow(hh->hwnd); hh->hwnd = nullptr; }   // 1) PENCERE
            if (hh->dev) { hh->dev->Release(); hh->dev = nullptr; }
            ImGui::SetCurrentContext(hh->ctx);                                // 2) IMGUI BAĞLAMI
            ImGui_ImplDX9_Shutdown();
            ImGui_ImplWin32_Shutdown();
            ImGui::DestroyContext(hh->ctx);
            delete hh;
        }
        g_hosts.clear();
        ImGui::SetCurrentContext(g_mainCtx);
    }
    ImGui_ImplDX9_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    CleanupDevice();
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    return 0;
}
)MAINDX9",
// ---- dx10 ----
R"MAINDX10(// main.cpp — IMGUI_GOD_SSSTIER üretimi (DirectX 10)
#include "Global.h"
#include "__STARTFORM__.h"
#include "imgui/backends/imgui_impl_win32.h"
#include "imgui/backends/imgui_impl_dx10.h"
#include <d3d10_1.h>
#include <d3d10.h>
#include <dxgi.h>
#pragma comment(lib, "d3d10.lib")
#pragma comment(lib, "d3dcompiler.lib")

static ID3D10Device* g_dev = nullptr;
static IDXGISwapChain* g_swap = nullptr;
static ID3D10RenderTargetView* g_rtv = nullptr;
static UINT g_rw = 0, g_rh = 0;
extern LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

static void CreateRTV() {
    ID3D10Texture2D* back = nullptr;
    g_swap->GetBuffer(0, IID_PPV_ARGS(&back));
    if (back) { g_dev->CreateRenderTargetView(back, nullptr, &g_rtv); back->Release(); }
}
static void CleanupRTV() { if (g_rtv) { g_rtv->Release(); g_rtv = nullptr; } }
static bool CreateDeviceD3D(HWND hwnd) {
    DXGI_SWAP_CHAIN_DESC scd = {};
    scd.BufferCount = 2;
    scd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.OutputWindow = hwnd;
    scd.SampleDesc.Count = 1;
    scd.Windowed = TRUE;
    scd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    UINT flags = 0;
    D3D10CreateDeviceAndSwapChain(nullptr, D3D10_DRIVER_TYPE_HARDWARE, nullptr, flags, D3D10_SDK_VERSION, &scd, &g_swap, &g_dev);
    if (!g_dev) return false;
    CreateRTV();
    return true;
}
static void CleanupDevice() {
    CleanupRTV();
    if (g_swap) { g_swap->Release(); g_swap = nullptr; }
    if (g_dev) { g_dev->Release(); g_dev = nullptr; }
}
// v7.6 "Panel: YOK" — HER FORM KENDİ ÇERÇEVESİZ PENCERESİNDE:
//   ShowForm("Form2") → Form2 YENİ bir masaüstü penceresi olarak açılır
//   (Form1 açık kalır — iki ayrı pencere, boyutlar KARIŞMAZ). Her form
//   penceresi: WS_POPUP (çerçeve yok) + kendi takas zinciri/cihazı + kendi
//   ImGui bağlamı. ImGui başlık çubuğu pencereyi TAŞIR (WM_NCHITTEST →
//   HTCAPTION), kenarlardan boyutlanır, ImGui'nin KÜÇÜK standart X düğmesi
//   formu TAM kapatır (CloseForm — durum sıfırlanır). Tüm formlar kapanınca
//   uygulama biter. "Panel: VAR" (varsayılan) → tek 'IMOD — Uygulama' konak
//   penceresi (klasik mod — bu hiçbir şey aktif değil).
static const wchar_t* g_wcName = L"IMODApp";
static HINSTANCE g_hInst = nullptr;

static bool g_ownWin = __OWNWINDOW__;   // true = "Panel: YOK" (formlar kendi penceresinde)
struct FormHost {
    IMOD::FormBase* form = nullptr;
    HWND hwnd = nullptr;
    DWORD style = 0;
    IDXGISwapChain* swap = nullptr;          // bu pencerenin takas zinciri
    ID3D10RenderTargetView* rtv = nullptr;
    ImGuiContext* ctx = nullptr;             // bu formun ImGui bağlamı
    UINT rw = 0, rh = 0;                     // bekleyen yeniden boyutlandırma
    int titleBarH = 29;                      // WM_NCHITTEST sürükleme şeridi
    bool dying = false;   // v7.7: pencere kapanıyor — WndProc ImGui'e dokunmaz
};
static void HostCreateRTV(FormHost& h) {
    ID3D10Texture2D* back = nullptr;
    if (h.swap) h.swap->GetBuffer(0, IID_PPV_ARGS(&back));
    if (back) { g_dev->CreateRenderTargetView(back, nullptr, &h.rtv); back->Release(); }
}
static void HostCleanupRTV(FormHost& h) { if (h.rtv) { h.rtv->Release(); h.rtv = nullptr; } }

static std::vector<FormHost*> g_hosts;
static FormHost* HostByHwnd(HWND h) { for (auto* p : g_hosts) if (p->hwnd == h) return p; return nullptr; }
static FormHost* HostByForm(IMOD::FormBase* f) { for (auto* p : g_hosts) if (p->form == f) return p; return nullptr; }

static std::wstring HostUtf8ToWide(const char* s) {
    std::wstring o; if (!s) return o;
    while (*s) {
        unsigned char c = (unsigned char)*s++;
        unsigned cp = c; int extra = 0;
        if (c >= 0xF0) { cp = c & 0x07; extra = 3; }
        else if (c >= 0xE0) { cp = c & 0x0F; extra = 2; }
        else if (c >= 0xC0) { cp = c & 0x1F; extra = 1; }
        for (int i = 0; i < extra && *s; i++) { cp = (cp << 6) | ((unsigned char)*s++ & 0x3F); }
        if (cp < 0x10000) o += (wchar_t)cp;
        else { cp -= 0x10000; o += (wchar_t)(0xD800 + (cp >> 10)); o += (wchar_t)(0xDC00 + (cp & 0x3FF)); }
    }
    return o;
}

// v7.6 — çerçevesiz hit-test (form penceresi başına): ImGui başlık şeridi =
// taşıma (HTCAPTION), kenarlar = boyutlandırma, sağ-üst köşe (ImGui'nin küçük
// X düğmesi) = istemci — tıklama ImGui'e gitsin.
static LRESULT NcHitTest(HWND hWnd, LPARAM lParam) {
    FormHost* h = HostByHwnd(hWnd);
    int tbh = h ? h->titleBarH : 29;
    POINT pt = { (SHORT)LOWORD(lParam), (SHORT)HIWORD(lParam) };
    ScreenToClient(hWnd, &pt);
    RECT rc; GetClientRect(hWnd, &rc);
    if (pt.x < rc.left || pt.x >= rc.right || pt.y < rc.top || pt.y >= rc.bottom)
        return HTNOWHERE;
    if (pt.x >= rc.right - 36 && pt.x < rc.right - 4 && pt.y >= 3 && pt.y < tbh - 4)
        return HTCLIENT;                    // X (kapat) düğmesi alanı → ImGui
    const int E = 6, G = 20;                // kenar kalınlığı / sağ-alt tutamağı
    if (pt.x >= rc.right - G && pt.y >= rc.bottom - G) return HTBOTTOMRIGHT;
    bool l = pt.x < rc.left + E, r = pt.x >= rc.right - E;
    bool t = pt.y < rc.top + E,  b = pt.y >= rc.bottom - E;
    if (l || r || t || b) {
        if (t && l) return HTTOPLEFT;
        if (t && r) return HTTOPRIGHT;
        if (b && l) return HTBOTTOMLEFT;
        if (b && r) return HTBOTTOMRIGHT;
        if (t) return HTTOP;
        if (b) return HTBOTTOM;
        return l ? HTLEFT : HTRIGHT;
    }
    if (pt.y < tbh) return HTCAPTION;       // ImGui başlık şeridi → pencereyi TAŞI
    return HTCLIENT;
}
// form penceresi oluştur (form ilk kez görünür olduğunda) — pencere + cihaz
// nesneleri + ImGui bağlamı (fontlar/tema bağlam başına uygulanır)
static FormHost* HostEnsure(IMOD::FormBase* f) {
    FormHost* e = HostByForm(f);
    if (e) return e;
    if (!g_dev) return nullptr;
    FormHost* h = new FormHost();
    h->form = f;
    h->style = WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX;
    int w = f->DesignW > 0 ? f->DesignW : 430;
    int ht = f->DesignH > 0 ? f->DesignH : 460;
    RECT wr = { 0, 0, w, ht };
    AdjustWindowRect(&wr, h->style, FALSE);
    int ww = wr.right - wr.left, wh = wr.bottom - wr.top;
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    int idx = (int)g_hosts.size();
    int x = (sw - ww) / 2, y = (sh - wh) / 2;                            // ilk form: ortala
    if (idx > 0) { x = 60 + (idx % 12) * 36; y = 60 + (idx % 12) * 36; } // sonrakiler: basamaklı
    if (x < 0) x = 0; if (y < 0) y = 0;
    const char* t8 = (f->Title && *f->Title) ? f->Title : f->Name;
    h->hwnd = CreateWindowExW(WS_EX_APPWINDOW, g_wcName, HostUtf8ToWide(t8).c_str(), h->style,
                              x, y, ww, wh, nullptr, nullptr, g_hInst, nullptr);
    if (!h->hwnd) { delete h; return nullptr; }
    // takas zinciri: PAYLAŞILAN D3D cihazı üzerinde ek zincir (aynı fabrika)
    DXGI_SWAP_CHAIN_DESC scd = {};
    scd.BufferCount = 2;
    scd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.OutputWindow = h->hwnd;
    scd.SampleDesc.Count = 1;
    scd.Windowed = TRUE;
    scd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    IDXGIDevice* dxgiDev = nullptr; IDXGIAdapter* ad = nullptr; IDXGIFactory* fac = nullptr;
    bool ok = false;
    if (SUCCEEDED(g_dev->QueryInterface(IID_PPV_ARGS(&dxgiDev))) &&
        SUCCEEDED(dxgiDev->GetAdapter(&ad)) &&
        SUCCEEDED(ad->GetParent(IID_PPV_ARGS(&fac))))
        ok = SUCCEEDED(fac->CreateSwapChain(g_dev, &scd, &h->swap));
    if (dxgiDev) dxgiDev->Release();
    if (ad) ad->Release();
    if (fac) fac->Release();
    if (!ok || !h->swap) { DestroyWindow(h->hwnd); delete h; return nullptr; }
    HostCreateRTV(*h);
    h->ctx = ImGui::CreateContext();
    ImGui::SetCurrentContext(h->ctx);
    IMOD::SetupFonts();                     // fonts/DejaVu*.ttf — bağlam başına
    ImGuiIO& hio = ImGui::GetIO(); (void)hio;
    hio.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    hio.IniFilename = nullptr;              // imgui.ini YOK → TASARIM boyutu
    __THEMECALL__
    ImGui_ImplWin32_Init(h->hwnd);
    ImGui_ImplDX10_Init(g_dev);
    g_hosts.push_back(h);
    ShowWindow(h->hwnd, SW_SHOW);
    UpdateWindow(h->hwnd);
    return h;
}LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    // v7.6: her form penceresi KENDİ ImGui bağlamına konuşur — işlemden SONRA
    // önceki bağlam geri yüklenir (mesaj pompası herhangi bir bağlamdayken
    // senkron mesaj gelebilir; bağlam sızmasın diye kaydet/geri-yükle)
    FormHost* hh = HostByHwnd(hWnd);
    // v7.7 KAPATMA ÇÖKÜŞÜ DÜZELTMESİ: pencere kapanırken (dying) ImGui
    // işleyicisine ASLA girme — bağlam yok edildikten sonra gelen mesajlar
    // SERBEST belleği okur (imgui_impl_win32.cpp:641 okuma ihlali bd=0x..F7).
    ImGuiContext* _prevCtx = nullptr;
    bool _skip = (hh && hh->dying);
    if (!_skip && hh && hh->ctx) { _prevCtx = ImGui::GetCurrentContext(); ImGui::SetCurrentContext(hh->ctx); }
    bool _handled = !_skip && ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam) != 0;
    if (_prevCtx) ImGui::SetCurrentContext(_prevCtx);
    if (_handled) return true;
    switch (msg) {
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED) return 0;
        if (hh) { hh->rw = LOWORD(lParam); hh->rh = HIWORD(lParam); }
        else { g_rw = LOWORD(lParam); g_rh = HIWORD(lParam); }
        return 0;
    case WM_GETMINMAXINFO:                  // v7.6: form penceresi aşırı küçülmesin
        if (hh) { MINMAXINFO* mmi = (MINMAXINFO*)lParam; mmi->ptMinTrackSize.x = 140; mmi->ptMinTrackSize.y = 100; return 0; }
        break;
    case WM_CLOSE:                          // v7.6: formu kapatmak = O formu TAM kapatmak
        if (hh && hh->form) { hh->form->Close(); return 0; }
        break;                              // konak pencere → varsayılan akış
    case WM_NCHITTEST:                      // v7.6 "Panel: YOK": çerçevesiz sürükle/boyutlandır
        if (g_ownWin && hh) return NcHitTest(hWnd, lParam);
        break;
    case WM_SYSCOMMAND: if ((wParam & 0xfff0) == SC_KEYMENU) return 0; break;
    case WM_DESTROY:
        if (!g_ownWin || !hh) PostQuitMessage(0);   // konak yok edildi → çıkış
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}
IMOD::App* IMOD::g_app = nullptr;   // Global.h extern tanımı (file scope)
static HWND g_mainHwnd = nullptr;
static ImGuiContext* g_mainCtx = nullptr;   // konak pencerenin ImGui bağlamı (Panel:YOK'ta gizli)

// v7.6 "Panel: YOK": App::Frame bu işlevi çağırır — form KENDİ penceresinde
// çizilir (pencere yoksa açılır). OnLoad/Timer'lar da DOĞRU ImGui bağlamı
// aktifken burada çalışır.
static void HostFrameCB(IMOD::FormBase* f, float dt) {
    FormHost* h = HostEnsure(f);
    if (!h) return;
    ImGui::SetCurrentContext(h->ctx);
    if (h->rw != 0 || h->rh != 0) {         // pencere boyutlandı → arabellekler
        ImGui_ImplDX10_InvalidateDeviceObjects();
        HostCleanupRTV(*h);
        h->swap->ResizeBuffers(0, h->rw, h->rh, DXGI_FORMAT_UNKNOWN, 0);
        h->rw = h->rh = 0;
        HostCreateRTV(*h);
    }
    ImGui_ImplDX10_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    if (!f->Loaded) { f->OnLoad(); f->Loaded = true; }
    f->TickTimers(dt);
    f->Render();
    h->titleBarH = (int)(ImGui::GetStyle().FramePadding.y * 2.0f + ImGui::GetFontSize()) + 1;
    ImGui::Render();
    const float clear[] = { 0.08f, 0.09f, 0.12f, 1.00f };
    g_dev->OMSetRenderTargets(1, &h->rtv, nullptr);
    g_dev->ClearRenderTargetView(h->rtv, clear);
    ImGui_ImplDX10_RenderDrawData(ImGui::GetDrawData());
    h->swap->Present(1, 0);
}
int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int) {
    WNDCLASSEXW wc = { sizeof(wc), CS_CLASSDC, WndProc, 0L, 0L, hInst, nullptr, nullptr, nullptr, nullptr, L"IMODApp", nullptr };
    RegisterClassExW(&wc);
    // v7.5 pencere modu:
    //   "Panel: VAR" → 'IMOD — Uygulama' KONAK penceresi (1280x800, çerçeveli —
    //                   formlar panel İÇİNDE yüzen ImGui pencereleridir)
    //   "Panel: YOK" → çerçeve YOK (WS_POPUP): açılış formunun ImGui başlık
    //                   çubuğu pencerenin kendisidir; istemci alanı = TASARIM
    //                   boyutu. Masaüstünde serbest taşınır/boyutlanır.
    const DWORD winStyle = g_ownWin ? (DWORD)(WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX)
                                    : (DWORD)WS_OVERLAPPEDWINDOW;
    RECT appRect = { 0, 0, __APPW__, __APPH__ };
    AdjustWindowRect(&appRect, winStyle, FALSE);
    HWND hwnd = CreateWindowExW(g_ownWin ? WS_EX_APPWINDOW : 0L, wc.lpszClassName, L"IMOD — Uygulama", winStyle,
        100, 100, appRect.right - appRect.left, appRect.bottom - appRect.top, nullptr, nullptr, wc.hInstance, nullptr);
    g_mainHwnd = hwnd;
    if (!CreateDeviceD3D(hwnd)) { MessageBoxW(hwnd, L"D3D10 cihazı oluşturulamadı.", L"Hata", MB_OK | MB_ICONERROR); return 1; }
    if (!g_ownWin) { ShowWindow(hwnd, SW_SHOWDEFAULT); UpdateWindow(hwnd); }   // v7.6: Panel:YOK → konak GİZLİ kalır

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    g_mainCtx = ImGui::GetCurrentContext();   // v7.6: konak bağlamı (formlarınki ayrı)
    IMOD::SetupFonts();   // fonts/DejaVu*.ttf — Türkçe karakter desteği
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;   // v7.4: imgui.ini YOK → her açılışta TASARIM boyutu (WYSIWYG)
    __THEMECALL__
    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX10_Init(g_dev);

    IMOD::App app;
    IMOD::g_app = &app;
    app.HostFrame = g_ownWin ? HostFrameCB : nullptr;   // v7.6: her form KENDİ penceresinde çizilir
    __STARTFORM__ __STARTVAR__;                   // açılış formu (editörde işaretlenen)
    __STARTVAR__.Name = "__STARTFORM__";         // GotoForm/ShowForm ada göre bulur
    __STARTVAR__.DesignW = __STARTW__;            // tasarım boyutu (Panel:YOK pencere boyutu)
    __STARTVAR__.DesignH = __STARTH__;
    __STARTVAR__.Title = u8"__STARTTITLE__";      // Panel:YOK → görev çubuğu başlığı (ImGui başlığı da bu)
    app.Register(&__STARTVAR__);
    __STARTVAR__.Show();

    bool done = false;
    while (!done) {
        MSG msg;
        while (PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg); DispatchMessage(&msg);
            if (msg.message == WM_QUIT) done = true;
        }
        if (done) break;
        // v7.6 DÜZELTME: mesaj pompası (form pencereleri) ImGui bağlamını
        // değiştirmiş olabilir — ana pencerenin bağlamını HER KARE yeniden kur
        if (g_ownWin) ImGui::SetCurrentContext(g_mainCtx);
        if (g_rw != 0 && g_rh != 0) {
            ImGui_ImplDX10_InvalidateDeviceObjects();
            CleanupRTV();
            g_swap->ResizeBuffers(0, g_rw, g_rh, DXGI_FORMAT_UNKNOWN, 0);
            g_rw = g_rh = 0;
            CreateRTV();
        }
        ImGui_ImplDX10_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        if (!app.AnyVisible()) PostQuitMessage(0);
        app.Frame(io.DeltaTime);
        // v7.6 "Panel: YOK": gizlenen formların pencereleri de gizlensin
        // (HideForm/GotoForm/CloseForm + X düğmesi pencereye burada yansır) ve
        // ANA ImGui bağlamına dön (formlar kendi bağlamlarına geçmiş olabilir)
        if (g_ownWin) {
            for (auto* hh : g_hosts)
                if (!hh->form->Visible && IsWindowVisible(hh->hwnd)) ShowWindow(hh->hwnd, SW_HIDE);
            ImGui::SetCurrentContext(g_mainCtx);
        }
        ImGui::Render();
        const float clear[] = { 0.08f, 0.09f, 0.12f, 1.00f };
        g_dev->OMSetRenderTargets(1, &g_rtv, nullptr);
        g_dev->ClearRenderTargetView(g_rtv, clear);
        ImGui_ImplDX10_RenderDrawData(ImGui::GetDrawData());
        g_swap->Present(1, 0);
    }
    // v7.7 KAPATMA ÇÖKÜŞÜ DÜZELTMESİ: pencereyi ÖNCE yok et, ImGui bağlamını
    // SONRA kapat (v7.6 ters sıra → imgui_impl_win32.cpp:641 okuma ihlali).
    if (g_ownWin) {
        for (auto* hh : g_hosts) hh->dying = true;          // WndProc: ImGui'e dokunma
        for (auto* hh : g_hosts) {
            if (hh->hwnd) { DestroyWindow(hh->hwnd); hh->hwnd = nullptr; }   // 1) PENCERE
            HostCleanupRTV(*hh);
            if (hh->swap) { hh->swap->Release(); hh->swap = nullptr; }
            ImGui::SetCurrentContext(hh->ctx);                                // 2) IMGUI BAĞLAMI
            ImGui_ImplDX10_Shutdown();
            ImGui_ImplWin32_Shutdown();
            ImGui::DestroyContext(hh->ctx);
            delete hh;
        }
        g_hosts.clear();
        ImGui::SetCurrentContext(g_mainCtx);
    }
    ImGui_ImplDX10_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    CleanupDevice();
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    return 0;
}
)MAINDX10",
// ---- dx12 ----
    #include "main_dx12_template.inc"
    ,
// ---- opengl3 ----
R"MAINGL3(// main.cpp — IMGUI_GOD_SSSTIER üretimi (OpenGL 3)
#include "Global.h"
#include "__STARTFORM__.h"
#include "imgui/backends/imgui_impl_win32.h"
#include "imgui/backends/imgui_impl_opengl3.h"
#include <tchar.h>
#include <windows.h>
#include <GL/gl.h>   // v7.4: glViewport/glClearColor için (eski şablonda eksikti)
#pragma comment(lib, "opengl32.lib")

extern LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
static HDC g_hdc; static HGLRC g_hrc;
static bool CreateGL(HWND hwnd) {
    g_hdc = GetDC(hwnd);
    PIXELFORMATDESCRIPTOR pfd = {};
    pfd.nSize = sizeof pfd;
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DOUBLEBUFFER | PFD_SUPPORT_OPENGL | PFD_DRAW_TO_WINDOW;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    int fmt = ChoosePixelFormat(g_hdc, &pfd);
    if (!fmt) return false;
    if (!SetPixelFormat(g_hdc, fmt, &pfd)) return false;
    g_hrc = wglCreateContext(g_hdc);
    if (!g_hrc) return false;
    if (!wglMakeCurrent(g_hdc, g_hrc)) return false;
    return true;
}
// v7.6 "Panel: YOK" — HER FORM KENDİ ÇERÇEVESİZ PENCERESİNDE:
//   ShowForm("Form2") → Form2 YENİ bir masaüstü penceresi olarak açılır
//   (Form1 açık kalır — iki ayrı pencere, boyutlar KARIŞMAZ). Her form
//   penceresi: WS_POPUP (çerçeve yok) + kendi takas zinciri/cihazı + kendi
//   ImGui bağlamı. ImGui başlık çubuğu pencereyi TAŞIR (WM_NCHITTEST →
//   HTCAPTION), kenarlardan boyutlanır, ImGui'nin KÜÇÜK standart X düğmesi
//   formu TAM kapatır (CloseForm — durum sıfırlanır). Tüm formlar kapanınca
//   uygulama biter. "Panel: VAR" (varsayılan) → tek 'IMOD — Uygulama' konak
//   penceresi (klasik mod — bu hiçbir şey aktif değil).
static const wchar_t* g_wcName = L"IMODApp";
static HINSTANCE g_hInst = nullptr;

static bool g_ownWin = __OWNWINDOW__;   // true = "Panel: YOK" (formlar kendi penceresinde)
struct FormHost {
    IMOD::FormBase* form = nullptr;
    HWND hwnd = nullptr;
    DWORD style = 0;
    HDC hdc = nullptr;                        // bu pencerenin GL yüzeyi
    HGLRC hrc = nullptr;                      // bu pencerenin GL bağlamı
    ImGuiContext* ctx = nullptr;
    UINT rw = 0, rh = 0;
    int titleBarH = 29;
    bool dying = false;   // v7.7: pencere kapanıyor — WndProc ImGui'e dokunmaz
};

static std::vector<FormHost*> g_hosts;
static FormHost* HostByHwnd(HWND h) { for (auto* p : g_hosts) if (p->hwnd == h) return p; return nullptr; }
static FormHost* HostByForm(IMOD::FormBase* f) { for (auto* p : g_hosts) if (p->form == f) return p; return nullptr; }

static std::wstring HostUtf8ToWide(const char* s) {
    std::wstring o; if (!s) return o;
    while (*s) {
        unsigned char c = (unsigned char)*s++;
        unsigned cp = c; int extra = 0;
        if (c >= 0xF0) { cp = c & 0x07; extra = 3; }
        else if (c >= 0xE0) { cp = c & 0x0F; extra = 2; }
        else if (c >= 0xC0) { cp = c & 0x1F; extra = 1; }
        for (int i = 0; i < extra && *s; i++) { cp = (cp << 6) | ((unsigned char)*s++ & 0x3F); }
        if (cp < 0x10000) o += (wchar_t)cp;
        else { cp -= 0x10000; o += (wchar_t)(0xD800 + (cp >> 10)); o += (wchar_t)(0xDC00 + (cp & 0x3FF)); }
    }
    return o;
}

// v7.6 — çerçevesiz hit-test (form penceresi başına): ImGui başlık şeridi =
// taşıma (HTCAPTION), kenarlar = boyutlandırma, sağ-üst köşe (ImGui'nin küçük
// X düğmesi) = istemci — tıklama ImGui'e gitsin.
static LRESULT NcHitTest(HWND hWnd, LPARAM lParam) {
    FormHost* h = HostByHwnd(hWnd);
    int tbh = h ? h->titleBarH : 29;
    POINT pt = { (SHORT)LOWORD(lParam), (SHORT)HIWORD(lParam) };
    ScreenToClient(hWnd, &pt);
    RECT rc; GetClientRect(hWnd, &rc);
    if (pt.x < rc.left || pt.x >= rc.right || pt.y < rc.top || pt.y >= rc.bottom)
        return HTNOWHERE;
    if (pt.x >= rc.right - 36 && pt.x < rc.right - 4 && pt.y >= 3 && pt.y < tbh - 4)
        return HTCLIENT;                    // X (kapat) düğmesi alanı → ImGui
    const int E = 6, G = 20;                // kenar kalınlığı / sağ-alt tutamağı
    if (pt.x >= rc.right - G && pt.y >= rc.bottom - G) return HTBOTTOMRIGHT;
    bool l = pt.x < rc.left + E, r = pt.x >= rc.right - E;
    bool t = pt.y < rc.top + E,  b = pt.y >= rc.bottom - E;
    if (l || r || t || b) {
        if (t && l) return HTTOPLEFT;
        if (t && r) return HTTOPRIGHT;
        if (b && l) return HTBOTTOMLEFT;
        if (b && r) return HTBOTTOMRIGHT;
        if (t) return HTTOP;
        if (b) return HTBOTTOM;
        return l ? HTLEFT : HTRIGHT;
    }
    if (pt.y < tbh) return HTCAPTION;       // ImGui başlık şeridi → pencereyi TAŞI
    return HTCLIENT;
}
// form penceresi oluştur (form ilk kez görünür olduğunda) — pencere + cihaz
// nesneleri + ImGui bağlamı (fontlar/tema bağlam başına uygulanır)
static FormHost* HostEnsure(IMOD::FormBase* f) {
    FormHost* e = HostByForm(f);
    if (e) return e;

    FormHost* h = new FormHost();
    h->form = f;
    h->style = WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX;
    int w = f->DesignW > 0 ? f->DesignW : 430;
    int ht = f->DesignH > 0 ? f->DesignH : 460;
    RECT wr = { 0, 0, w, ht };
    AdjustWindowRect(&wr, h->style, FALSE);
    int ww = wr.right - wr.left, wh = wr.bottom - wr.top;
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    int idx = (int)g_hosts.size();
    int x = (sw - ww) / 2, y = (sh - wh) / 2;                            // ilk form: ortala
    if (idx > 0) { x = 60 + (idx % 12) * 36; y = 60 + (idx % 12) * 36; } // sonrakiler: basamaklı
    if (x < 0) x = 0; if (y < 0) y = 0;
    const char* t8 = (f->Title && *f->Title) ? f->Title : f->Name;
    h->hwnd = CreateWindowExW(WS_EX_APPWINDOW, g_wcName, HostUtf8ToWide(t8).c_str(), h->style,
                              x, y, ww, wh, nullptr, nullptr, g_hInst, nullptr);
    if (!h->hwnd) { delete h; return nullptr; }
    // bu pencereye özgü OpenGL bağlamı (piksel biçimi pencere başına)
    h->hdc = GetDC(h->hwnd);
    PIXELFORMATDESCRIPTOR pfd = {};
    pfd.nSize = sizeof pfd;
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DOUBLEBUFFER | PFD_SUPPORT_OPENGL | PFD_DRAW_TO_WINDOW;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    int fmt = ChoosePixelFormat(h->hdc, &pfd);
    bool ok = fmt && SetPixelFormat(h->hdc, fmt, &pfd);
    if (ok) { h->hrc = wglCreateContext(h->hdc); ok = h->hrc && wglMakeCurrent(h->hdc, h->hrc); }
    if (!ok) {
        if (h->hrc) wglDeleteContext(h->hrc);
        if (h->hdc) ReleaseDC(h->hwnd, h->hdc);
        DestroyWindow(h->hwnd); delete h; return nullptr;
    }
    h->ctx = ImGui::CreateContext();
    ImGui::SetCurrentContext(h->ctx);
    IMOD::SetupFonts();                     // fonts/DejaVu*.ttf — bağlam başına
    ImGuiIO& hio = ImGui::GetIO(); (void)hio;
    hio.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    hio.IniFilename = nullptr;              // imgui.ini YOK → TASARIM boyutu
    __THEMECALL__
    ImGui_ImplWin32_InitForOpenGL(h->hwnd);
    ImGui_ImplOpenGL3_Init();
    g_hosts.push_back(h);
    ShowWindow(h->hwnd, SW_SHOW);
    UpdateWindow(h->hwnd);
    return h;
}LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    // v7.6: her form penceresi KENDİ ImGui bağlamına konuşur — işlemden SONRA
    // önceki bağlam geri yüklenir (mesaj pompası herhangi bir bağlamdayken
    // senkron mesaj gelebilir; bağlam sızmasın diye kaydet/geri-yükle)
    FormHost* hh = HostByHwnd(hWnd);
    // v7.7 KAPATMA ÇÖKÜŞÜ DÜZELTMESİ: pencere kapanırken (dying) ImGui
    // işleyicisine ASLA girme — bağlam yok edildikten sonra gelen mesajlar
    // SERBEST belleği okur (imgui_impl_win32.cpp:641 okuma ihlali bd=0x..F7).
    ImGuiContext* _prevCtx = nullptr;
    bool _skip = (hh && hh->dying);
    if (!_skip && hh && hh->ctx) { _prevCtx = ImGui::GetCurrentContext(); ImGui::SetCurrentContext(hh->ctx); }
    bool _handled = !_skip && ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam) != 0;
    if (_prevCtx) ImGui::SetCurrentContext(_prevCtx);
    if (_handled) return true;
    switch (msg) {
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED) return 0;
        if (hh) { hh->rw = LOWORD(lParam); hh->rh = HIWORD(lParam); return 0; }
        break;                              // konak → varsayılan
    case WM_GETMINMAXINFO:                  // v7.6: form penceresi aşırı küçülmesin
        if (hh) { MINMAXINFO* mmi = (MINMAXINFO*)lParam; mmi->ptMinTrackSize.x = 140; mmi->ptMinTrackSize.y = 100; return 0; }
        break;
    case WM_CLOSE:                          // v7.6: formu kapatmak = O formu TAM kapatmak
        if (hh && hh->form) { hh->form->Close(); return 0; }
        break;                              // konak pencere → varsayılan akış
    case WM_NCHITTEST:                      // v7.6 "Panel: YOK": çerçevesiz sürükle/boyutlandır
        if (g_ownWin && hh) return NcHitTest(hWnd, lParam);
        break;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU) return 0;
        break;
    case WM_DESTROY:
        if (!g_ownWin || !hh) PostQuitMessage(0);   // konak yok edildi → çıkış
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}
IMOD::App* IMOD::g_app = nullptr;   // Global.h extern tanımı (file scope)
static HWND g_mainHwnd = nullptr;
static ImGuiContext* g_mainCtx = nullptr;   // konak pencerenin ImGui bağlamı (Panel:YOK'ta gizli)

// v7.6 "Panel: YOK": App::Frame bu işlevi çağırır — form KENDİ penceresinde
// çizilir (pencere yoksa açılır). OnLoad/Timer'lar da DOĞRU ImGui bağlamı
// aktifken burada çalışır.
static void HostFrameCB(IMOD::FormBase* f, float dt) {
    FormHost* h = HostEnsure(f);
    if (!h) return;
    ImGui::SetCurrentContext(h->ctx);
    if (!wglMakeCurrent(h->hdc, h->hrc)) return;
    h->rw = h->rh = 0;                       // GL viewport her kare istemciden okunur

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    if (!f->Loaded) { f->OnLoad(); f->Loaded = true; }
    f->TickTimers(dt);
    f->Render();
    h->titleBarH = (int)(ImGui::GetStyle().FramePadding.y * 2.0f + ImGui::GetFontSize()) + 1;
    ImGui::Render();
    int vw, vh; RECT vr; GetClientRect(h->hwnd, &vr); vw = vr.right; vh = vr.bottom;
    glViewport(0, 0, vw, vh);
    glClearColor(0.08f, 0.09f, 0.12f, 1.00f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    SwapBuffers(h->hdc);

}
int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int) {
    WNDCLASSEXW wc = { sizeof(wc), CS_CLASSDC, WndProc, 0L, 0L, hInst, nullptr, nullptr, nullptr, nullptr, L"IMODApp", nullptr };
    RegisterClassExW(&wc);
    // v7.5 pencere modu:
    //   "Panel: VAR" → 'IMOD — Uygulama' KONAK penceresi (1280x800, çerçeveli —
    //                   formlar panel İÇİNDE yüzen ImGui pencereleridir)
    //   "Panel: YOK" → çerçeve YOK (WS_POPUP): açılış formunun ImGui başlık
    //                   çubuğu pencerenin kendisidir; istemci alanı = TASARIM
    //                   boyutu. Masaüstünde serbest taşınır/boyutlanır.
    const DWORD winStyle = g_ownWin ? (DWORD)(WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX)
                                    : (DWORD)WS_OVERLAPPEDWINDOW;
    RECT appRect = { 0, 0, __APPW__, __APPH__ };
    AdjustWindowRect(&appRect, winStyle, FALSE);
    HWND hwnd = CreateWindowExW(g_ownWin ? WS_EX_APPWINDOW : 0L, wc.lpszClassName, L"IMOD — Uygulama", winStyle,
        100, 100, appRect.right - appRect.left, appRect.bottom - appRect.top, nullptr, nullptr, wc.hInstance, nullptr);
    g_mainHwnd = hwnd;
    if (!CreateGL(hwnd)) { MessageBoxW(hwnd, L"OpenGL bağlamı oluşturulamadı.", L"Hata", MB_OK | MB_ICONERROR); return 1; }
    if (!g_ownWin) { ShowWindow(hwnd, SW_SHOWDEFAULT); UpdateWindow(hwnd); }   // v7.6: Panel:YOK → konak GİZLİ kalır

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    g_mainCtx = ImGui::GetCurrentContext();   // v7.6: konak bağlamı (formlarınki ayrı)
    IMOD::SetupFonts();   // fonts/DejaVu*.ttf — Türkçe karakter desteği
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;   // v7.4: imgui.ini YOK → her açılışta TASARIM boyutu (WYSIWYG)
    __THEMECALL__
    ImGui_ImplWin32_InitForOpenGL(hwnd);
    ImGui_ImplOpenGL3_Init();

    IMOD::App app;
    IMOD::g_app = &app;
    app.HostFrame = g_ownWin ? HostFrameCB : nullptr;   // v7.6: her form KENDİ penceresinde çizilir
    __STARTFORM__ __STARTVAR__;                   // açılış formu (editörde işaretlenen)
    __STARTVAR__.Name = "__STARTFORM__";         // GotoForm/ShowForm ada göre bulur
    __STARTVAR__.DesignW = __STARTW__;            // tasarım boyutu (Panel:YOK pencere boyutu)
    __STARTVAR__.DesignH = __STARTH__;
    __STARTVAR__.Title = u8"__STARTTITLE__";      // Panel:YOK → görev çubuğu başlığı (ImGui başlığı da bu)
    app.Register(&__STARTVAR__);
    __STARTVAR__.Show();

    bool done = false;
    while (!done) {
        MSG msg;
        while (PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg); DispatchMessage(&msg);
            if (msg.message == WM_QUIT) done = true;
        }
        if (done) break;
        // v7.6: konak GL + ImGui bağlamını HER KARE yeniden kur (form pencereleri
        // mesaj pompasında bağlamları değiştirmiş olabilir)
        if (g_ownWin) { wglMakeCurrent(g_hdc, g_hrc); ImGui::SetCurrentContext(g_mainCtx); }
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        if (!app.AnyVisible()) PostQuitMessage(0);
        app.Frame(io.DeltaTime);
        // v7.6 "Panel: YOK": gizlenen formların pencereleri de gizlensin
        // (HideForm/GotoForm/CloseForm + X düğmesi pencereye burada yansır) ve
        // ANA ImGui bağlamına dön (formlar kendi bağlamlarına geçmiş olabilir)
        if (g_ownWin) {
            for (auto* hh : g_hosts)
                if (!hh->form->Visible && IsWindowVisible(hh->hwnd)) ShowWindow(hh->hwnd, SW_HIDE);
            ImGui::SetCurrentContext(g_mainCtx);
            wglMakeCurrent(g_hdc, g_hrc);
        }
        ImGui::Render();
        int w, h; RECT r; GetClientRect(hwnd, &r); w = r.right; h = r.bottom;
        glViewport(0, 0, w, h);
        glClearColor(0.08f, 0.09f, 0.12f, 1.00f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        SwapBuffers(g_hdc);
    }
        wglMakeCurrent(g_hdc, g_hrc);
    // v7.7 KAPATMA ÇÖKÜŞÜ DÜZELTMESİ: GL yüzeyini + pencereyi ÖNCE yok et,
    // ImGui bağlamını SONRA kapat (v7.6 ters sıra → imgui_impl_win32.cpp:641 AV).
    if (g_ownWin) {
        for (auto* hh : g_hosts) hh->dying = true;          // WndProc: ImGui'e dokunma
        for (auto* hh : g_hosts) {
            wglMakeCurrent(nullptr, nullptr);                                 // 1) GL + PENCERE
            if (hh->hrc) { wglDeleteContext(hh->hrc); hh->hrc = nullptr; }
            if (hh->hdc) { ReleaseDC(hh->hwnd, hh->hdc); hh->hdc = nullptr; }
            if (hh->hwnd) { DestroyWindow(hh->hwnd); hh->hwnd = nullptr; }
            ImGui::SetCurrentContext(hh->ctx);                                // 2) IMGUI BAĞLAMI
            ImGui_ImplOpenGL3_Shutdown();
            ImGui_ImplWin32_Shutdown();
            ImGui::DestroyContext(hh->ctx);
            delete hh;
        }
        g_hosts.clear();
        ImGui::SetCurrentContext(g_mainCtx);
    }
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    wglMakeCurrent(nullptr, nullptr);
    if (g_hrc) wglDeleteContext(g_hrc);
    if (g_hdc) ReleaseDC(hwnd, g_hdc);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    return 0;
}
)MAINGL3",
};

// ---------------------------------------------------------------------------
// v7.7 "Proje: DLL" şablonu — dllmain.cpp (ENJEKSİYON modu).
// v8.4: DLL üretimi SEÇİLİ DX'i kullanır (dx8/dx9/dx10/dx11/dx12) —
// "hep DX11" kısıtı KALKTI. Backend bloğu __DLLBK__ yer tutucusundan gelir;
// konağın grafik motorundan yine bağımsız KENDİ cihazı/pencereleri vardır.
// ============================================================================
//  v8.0/v8.1 "Panel: SCENE" dizgileri — lpd3d gibi SAHNE YÜKLEYİCİ ==========
//  v8.1: gerçek metin2client testinin dersi — vtable dll İÇİNDE olmak
//  zorunda DEĞİL (Metin2 heap'e kopyalar!); doğrulama slot DEĞERLERİYLE
//  yapılır (mt2hook v2.4 "probe ile AYNI") + bilinen yol tablosu denenir.
//  GfxApiFinder probe v1.4 + mt2hook v2.4 tekniğinin ImGui'li hali:
//    1) API tespiti    : yüklü grafik DLL'leri + OYUN EXE import tablosu
//                        (statik import = KESİN kanıt — probe v1.4 yöntemi)
//    2) cihaz bulma     : exe'nin yazılabilir bölgeleri taranır (exe-desen),
//                        [exe+0x...] = IDirect3DDevice8/9* yolu bulunur;
//                        çoklu adayda [adres-4] komşusu IDirect3D* (ms_lpd3)
//                        olan aday tercih edilir (mt2hook v2.4 bulucu)
//    3) EndScene kancası: vtable yaması + KENDİNİ ONARMA (mt2hook v2.4);
//                        formlar oyunun KENDİ cihazında çizilir
//                        (fixed-function TL: D3DFVF_XYZRHW|DIFFUSE|TEX1 —
//                         "kırmızı kutu" tekniğinin ImGui'li hali)
//    4) girdi           : oyun penceresi alt sınıflanır → ImGui IO'ya akar
//  ImguimDemo_debug.txt: DLL'İN yanına yazılır (çöküş adli bilimi izi)
// ============================================================================
static const char* kSceneBlock = R"SCENEBLK(// ---- v8.0/v8.1 "Panel: SCENE" — SAHNE YÜKLEYİCİ (lpd3d gibi) ==================
// (bu blok yalnız "Panel: SCENE" tasarımıyla üretilen DLL'lerde vardır;
//  diğer DLL/EXE üretimlerinde blok BOŞTUR — davranış v7.9 ile AYNI)
//
// v8.1 DÜZELTMESİ (metin2client.exe gerçek testinden gelen ders):
//   v8.0, cihaz adayını "vtable d3d8.dll İÇİNDE" şartıyla doğruluyordu.
//   Metin2'nin GERÇEK render cihazında vtable dll içinde DEĞİLDİR — oyun
//   vtable'ı HEAP'E KOPYALAR (mt2hook.log kanıtı: dev=0x05692FA0,
//   vt=0x056932A0 = dev+0x300). Sonuç: gerçek cihaz reddedilmiş,
//   [exe+0x47EB30]'daki ms_lpd3 (IDirect3D8 FABRİKASI — vtable'ı dll içinde)
//   yanlışlıkla "cihaz" sanılmış; kanca HİÇ tetiklenmemiş → formlar sahnede
//   ASLA görünmemiş (F9'da pencere moduna düşünce form dışarıda görünüyor,
//   F9 ile sahneye dönünce KAYBOLUYORDU — oyun çökmemesi normal: kanca
//   geçerli bir vtable'ın boş slotuna kurulmuş, sadece hiç çağrılmıyordu).
//   v8.1 doğrulaması mt2hook v2.4'ün KANITLANMIŞ yolunu birebir izler:
//     1) v8.6: BİLİNEN YOL TABLOSU KALDIRILDI (kullanıcı talebi — hazır
//        ofset yerine EXE-DESEN bulucu: oyunun CreateDevice çağrısının
//        makine kodundan cihaz globalinin adresi OTOMATİK bulunur)
//     2) PROBE cihazı: DLL kendi mini cihazını yaratır (gizli 1x1 pencere);
//        adayın vtable SLOT DEĞERLERİ probe ile karşılaştırılır
//        ("probe ile AYNI" — mt2hook v2.4'ün aday doğrulaması). Heap'e
//        kopyalanmış vtable slot DEĞERLERİ aynı olduğu için GEÇER;
//        fabrika/yanlış nesne (slotları tesadüfen dll aralığına düşen)
//        ASLA geçemez
//     3) exe-desen tarama (yedek): vtable ADRESİNE bakılmaz — BeginScene/
//        EndScene/Clear/Reset/Present/CreateTexture slotlarının DEĞERLERİ
//        dll aralığında aranır + [adres-4] komşusu IDirect3D8* (ms_lpd3)
//        olan aday tercih edilir (mt2hook v2.4 bulucu)
//   Ek güvenceler:
//     * SAHNE BEKÇİSİ: kanca kuruldu ama 15 sn'dir EndScene gelmiyorsa
//       formlar OTOMATİK pencere moduna döner — form KAYBI YOK (v8.0'daki
//       "ikinci F9'da form kayboldu" senaryosu artık imkânsız)
//     * cihaz globali değişirse bekçi YENİ vtable'ı yamalar (oyun device
//       yeniden doğurduğunda kanca düşmez)
//     * sahne çiziminde SetViewport ile PENCERE KIRPMA (D3D8/9'da scissor
//       yok — klasik dx8 overlay tekniği)
//     * ImguimDemo_debug.txt kalp atışı ([HB]) + ilk tetiklenme kanıtı
#include <cstdio>
#include <stdint.h>
#include <stdarg.h>
#if defined(_MSC_VER)
#include <intrin.h>
#define SC_RET() ((void*)_ReturnAddress())      // MSVC: oyunun çağırdığı adres
#else
#define SC_RET() ((void*)__builtin_return_address(0))   // GCC/MinGW/Zig
#endif

// ---- vtable indeksleri (resmi d3d8.h/d3d9.h'den birebir — ABI sabittir) ------
// D3D8: mt2hook v2.4'te GERÇEK oyunda doğrulandı (Reset=14, EndScene=35,
//       Clear=36 — kırmızı kutu bu slotlarla çizildi).
// D3D9: SetDialogBoxMode=20 dahil tam sayım (EndScene=42 — klasik kanca indeksi).
struct ScApiTable {
    const char* dllName, *ifName;
    int EndScene, Reset, CreateTexture, SetViewport, GetViewport,
        SetRenderState, GetRenderState, GetTexture, SetTexture,
        GetTSS, SetTSS, DrawUP, SetVS, GetVS, SetPS, GetPS,
        SetFVF, GetFVF, TexLock, TexUnlock;
    int BeginScene, Clear, Present;   // v8.1: probe profili + kanıt logları
};
static const ScApiTable SC_D3D8 = { "d3d8.dll", "IDirect3DDevice8",
    35, 14, 20, 40, 41, 50, 51, 60, 61, 62, 63, 72, 76, 77, 88, 89, -1, -1, 16, 17, 34, 36, 15 };
static const ScApiTable SC_D3D9 = { "d3d9.dll", "IDirect3DDevice9",
    42, 16, 23, 47, 48, 57, 58, 64, 65, 66, 67, 83, 92, 93, 107, 108, 89, 90, 19, 20, 41, 43, 17 };
// ---- sabitler (d3d8types.h / d3d9types.h — iki API'de AYNI değerler) --------
static const unsigned long SC_RS_ZENABLE=7, SC_RS_ZWRITE=14, SC_RS_ALPHATEST=15,
    SC_RS_SRCBLEND=19, SC_RS_DESTBLEND=20, SC_RS_CULLMODE=22,
    SC_RS_ALPHABLEND=27, SC_RS_LIGHTING=137;
static const unsigned long SC_TSS_COLOROP=1, SC_TSS_COLORARG1=2, SC_TSS_COLORARG2=3,
    SC_TSS_ALPHAOP=4, SC_TSS_ALPHAARG1=5, SC_TSS_ALPHAARG2=6;
static const unsigned long SC_TA_DIFFUSE=0, SC_TA_TEXTURE=2, SC_TOP_MODULATE=4;
static const unsigned long SC_BLEND_SRCALPHA=5, SC_BLEND_INVSRCALPHA=6;
static const unsigned long SC_FMT_ARGB=21, SC_POOL_MANAGED=1, SC_PT_TRI=4;
static const unsigned long SC_FVF_TL = 0x4u | 0x40u | 0x100u;  // XYZRHW|DIFFUSE|TEX1

// ---- sahne durumu -----------------------------------------------------------
static const ScApiTable* g_scTab = nullptr;    // null = sahne kurulu değil
static HMODULE    g_scDll = nullptr;
static uintptr_t  g_scDllBase = 0, g_scDllSize = 0;
static void*      g_scDev = nullptr;           // yamalanan cihaz
static uintptr_t  g_scSlotAddr = 0;            // [exe+X] — cihaz globalinin adresi
static void*      g_scOrig = nullptr;          // orijinal EndScene
static volatile LONG g_scInstalled = 0, g_scBusy = 0;
static unsigned   g_scFrames = 0;
static ImGuiContext* g_scCtx = nullptr;
static HWND       g_scWnd = nullptr;           // oyunun penceresi — SADECE koordinat
                                               // çevrimi için (alt sınıf YOK — v8.5)
static void*      g_scFontTex = nullptr;
static DWORD      g_scTLast = 0;
static int        g_scVisLast = -1;
static volatile LONG g_scFrameOpen = 0;        // v8.8: NewFrame..Render arası AÇIK mı?
                                               // (yarım kare takibi — ImGui doğrulama kalkanı)
// v8.1: probe doğrulaması + sahne bekçisi
static uintptr_t  g_scProbe[6] = { 0, 0, 0, 0, 0, 0 }; // [Begin,End,Clear,Reset,Present,CreateTexture]
static bool       g_scProbeOk = false;
static uintptr_t  g_scProbeFor = 0;            // probe hangi dll için yapıldı (base)
static unsigned   g_scWatchFrames = 0;         // bekçi: son görülen kare sayacı
static DWORD      g_scWatchT = 0;              // bekçi: son ilerleme zamanı
static bool       g_scFellBack = false;        // bekçi: pencere moduna düşüldü mü
// ---- v8.6: ÇÖKÜŞ ADLİ BİLİMİ durumu (neden çöktü → .txt) ---------------------
static const char* g_scStage = "kurulum";      // SON AŞAMA — çöküş raporuna gider
static volatile LONG g_scFallReq = 0;          // SEH/VEH: pencere moduna düş isteği
static volatile LONG g_scVehHits = 0;          // DLL'imiz içindeki ölümcül istisna
static CRITICAL_SECTION g_dbgCs;               // log kilidi (İKİ thread yazar!)
static bool        g_dbgCsReady = false;
static FILE*       g_dbgF = nullptr;           // ImguimDemo_debug.txt
static wchar_t     g_dbgDirW[320] = {};        // DLL'İN klasörü (raporlar buraya)
static bool        g_dbgDirOk = false;
static char        g_selfName[64] = "ImguimDemo.dll";
static volatile LONG g_crashDone = 0;          // rapor yalnız BİR kez yazılır
static volatile LONG g_inCrash = 0;            // rapor yeniden-giriş kilidi
static void*       g_prevSuef = nullptr;       // önceki SUEF (zincir korunur)
static uintptr_t   g_selfBase = 0, g_selfEnd = 0;
struct ScModInfo { const char* name; uintptr_t b, e; };
static ScModInfo   g_scMods[16];
static int         g_scModN = 0;
typedef long (__stdcall* ScMiniDumpFn)(void*, unsigned long, void*, unsigned long,
                                       void*, void*, void*);
static ScMiniDumpFn g_pMiniDump = nullptr;     // dbghelp!MiniDumpWriteDump (varsa)

// ---- v8.6 LOG: ImguimDemo_debug.txt — DLL'İN YANI ----------------------------
// v8.5'e kadar iki hata vardı: (1) log'a OYUN thread'i ve RENDER thread'i
// KİLİTSİZ aynı FILE*'a yazardı → CRT iç yapısı bozulur → YIĞIN BOZULMASI =
// ÇÖKÜŞ KAYNAĞIYDI. (2) çöküş anında log aniden kesilirdi — NEDEN görünmezdi.
// Artık: kilitli + tick/thread etiketli; çöküşü VEH/SUEF/SEH yakalar, rapor
// ImguimDemo_crash.txt'ye düşer (aşağıda "v8.6: ÇÖKÜŞ ADLİ BİLİMİ").
static void ScLog(const char* fmt, ...) {
    FILE* f = g_dbgF;
    if (!f) return;
    if (g_dbgCsReady) EnterCriticalSection(&g_dbgCs);
    DWORD t = GetTickCount();
    fprintf(f, "[%lu.%03lu][t%lu] ", (unsigned long)(t / 1000),
            (unsigned long)(t % 1000), (unsigned long)GetCurrentThreadId());
    va_list ap; va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fflush(f);
    if (g_dbgCsReady) LeaveCriticalSection(&g_dbgCs);
}
static void ScLogOpen() {                 // v8.6: artık ImguimDemo_debug.txt
    if (g_dbgF) return;
    if (!g_dbgDirOk) return;
    wchar_t p[560];
    lstrcpynW(p, g_dbgDirW, 512); lstrcatW(p, L"\\ImguimDemo_debug.txt");
    g_dbgF = _wfopen(p, L"w");
}

// ---- okuma güvenliği + modül aralığı ---------------------------------------
static bool ScCanRead(uintptr_t a) {
    if (!a) return false;
    MEMORY_BASIC_INFORMATION m;
    if (!VirtualQuery((void*)a, &m, sizeof m)) return false;
    if (m.State != MEM_COMMIT) return false;
    if (m.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return false;
    return true;
}
static void ScModuleRange(HMODULE m, uintptr_t* b, uintptr_t* sz) {
    *b = *sz = 0;
    if (!m) return;
    uint8_t* p = (uint8_t*)m;
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)p;
    if (dos->e_magic != 0x5A4D) return;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(p + dos->e_lfanew);
    if (nt->Signature != 0x4550) return;
    *b = (uintptr_t)p;
    *sz = nt->OptionalHeader.SizeOfImage;
}
// ============================================================================
// ---- v8.6: ÇÖKÜŞ ADLİ BİLİMİ — "neden çöktü" artık .txt'TE YAZIYOR ----------
// Dosyalar (DLL'İN YANINA):
//   ImguimDemo_debug.txt  : adım adım iz (aşamalar, kareler, [HB] kalp atışı)
//   ImguimDemo_status.txt : tek satır canlı durum — injector.exe BUNU izler
//   ImguimDemo_crash.txt  : ÇÖKÜŞ RAPORU (istisna kodu + suçlu modül+ofset +
//                           erişim türü + yazmaçlar + yığın + SON AŞAMA)
//   ImguimDemo_crash.dmp  : minidump (dbghelp.dll varsa — Wine'da atlanır)
// Zincir: VEH (ilk şans; bizim DLL içindeki ölümcülü ANINDA raporlar — oyun
//         kendi __except'iyle yutarsa bile rapor YAZILMIŞ olur)
//         SUEF (son şans; zincirdeki önceki filtre KORUNUR — mt2hook v2.3)
//         SEH (MSVC/x64: ScFrame'i __try ile sarar → çöküş YAKALANIR, kanca
//              iner, formlar PENCERE moduna düşer → OYUN ÇALIŞMAYA DEVAM!)
// Çöküş anında CRT YASAK (yığın bozulmuş olabilir) → yalnız kernel32 +
// elle biçimleyici + statik tampon.
// ============================================================================
static void ScNsWriteAll(const wchar_t* path, const char* data, size_t len, bool append) {
    HANDLE h = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                           append ? OPEN_ALWAYS : CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    if (append) SetFilePointer(h, 0, nullptr, FILE_END);
    DWORD wr = 0;
    if (len) WriteFile(h, data, (DWORD)len, &wr, nullptr);
    if (!len || data[len - 1] != '\n') WriteFile(h, "\r\n", 2, &wr, nullptr);
    CloseHandle(h);
}
static char* ScAps(char* d, char* e, const char* s) {   // ekle: dizgi
    while (s && *s && d < e) *d++ = *s++;
    return d;
}
static char* ScApx(char* d, char* e, uintptr_t v) {     // ekle: 0xHEX
    if (d + 2 >= e) return d;
    *d++ = '0'; *d++ = 'x';
    char t[20]; int n = 0;
    do { unsigned h = (unsigned)(v & 0xF); t[n++] = (char)(h < 10 ? '0' + h : 'A' + h - 10); v >>= 4; } while (v && n < 20);
    while (n-- && d < e) *d++ = t[n];
    return d;
}
static char* ScApd(char* d, char* e, unsigned long v) { // ekle: ondalık
    char t[12]; int n = 0;
    do { t[n++] = (char)('0' + (v % 10)); v /= 10; } while (v);
    while (n-- && d < e) *d++ = t[n];
    return d;
}
static const char* ScExcName(unsigned long c) {
    switch (c) {
    case 0xC0000005: return "ERISIM IHMALI (Access Violation): gecersiz bellek OKUMA/YAZMA/CALISTIRMA";
    case 0xC000001D: return "GECERSIZ ISLEM KODU (bozuk islev isaretcisi / yanlis vtable slot cagrisi)";
    case 0xC0000025: return "IN-PAGE HATASI (bellek/disk erisimi)";
    case 0xC0000094: return "SIFIRA BOLME (tamsayi)";
    case 0xC0000096: return "AYRIKLI ISLEM (privileged instruction)";
    case 0xC00000FD: return "YIGIN TASMASI (stack overflow - sonsuz ozyineleme?)";
    case 0xC0000374: return "YIGIN BOZULMASI (heap corruption - cop isaretci/yazma yarisi)";
    case 0xC0000409: return "FASTFAIL (guvenlik kapanisi)";
    case 0x80000003: return "BREAKPOINT (int3)";
    case 0xE06D7363: return "C++ istisnasi";
    default:          return "bilinmeyen istisna";
    }
}
static void ScModCacheAdd(const char* name, const char* mod) {   // modül önbelleği
    if (g_scModN >= 16) return;
    HMODULE m = mod ? GetModuleHandleA(mod) : GetModuleHandleA(nullptr);
    if (!m) return;
    uintptr_t b = 0, sz = 0;
    ScModuleRange(m, &b, &sz);
    if (!b || !sz) return;
    g_scMods[g_scModN].name = name; g_scMods[g_scModN].b = b; g_scMods[g_scModN].e = b + sz;
    ++g_scModN;
}
static void ScModCacheAddSelf(const char* name) {
    if (g_scModN >= 16 || !g_selfBase) return;
    g_scMods[g_scModN].name = name; g_scMods[g_scModN].b = g_selfBase; g_scMods[g_scModN].e = g_selfEnd;
    ++g_scModN;
}
static const char* ScModOf(uintptr_t a, uintptr_t* offOut) {     // adres → "modül"
    for (int i = 0; i < g_scModN; i++)
        if (a >= g_scMods[i].b && a < g_scMods[i].e) {
            if (offOut) *offOut = a - g_scMods[i].b;
            return g_scMods[i].name;
        }
    return nullptr;
}
static char* ScModDescribe(char* d, char* e, uintptr_t a) {      // "modul+0xOFSET"
    uintptr_t off = 0;
    const char* m = ScModOf(a, &off);
    if (!m) return ScAps(d, e, "BILINMEYEN-BOLGE");
    d = ScAps(d, e, m); d = ScAps(d, e, "+");
    return ScApx(d, e, off);
}
static char    g_crBuf[12288];                   // statik: çöküşte yığın güvenilmez
static wchar_t g_crPath[360];
static void ScWriteMiniDump() {                  // dbghelp hazırsa ImguimDemo_crash.dmp
    if (!g_pMiniDump || !g_dbgDirOk) return;
    lstrcpynW(g_crPath, g_dbgDirW, 320); lstrcatW(g_crPath, L"\\ImguimDemo_crash.dmp");
    HANDLE hf = CreateFileW(g_crPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hf == INVALID_HANDLE_VALUE) return;
    g_pMiniDump(GetCurrentProcess(), GetCurrentProcessId(), hf,
                0 /*MiniDumpNormal*/, nullptr, nullptr, nullptr);
    CloseHandle(hf);
}
static void ScStatusHeartbeat() {                // v8.6: canlı durum (injector izler)
    if (!g_dbgDirOk) return;
    char b[192]; char* d = b; char* e = b + sizeof b - 2;
    d = ScAps(d, e, "ALIVE mod="); d = ScAps(d, e, g_sceneMode ? "SAHNE" : "PENCERE");
    if (g_scenePending) d = ScAps(d, e, "(cihaz-bekleniyor)");
    d = ScAps(d, e, " kanci="); d = ScApd(d, e, (unsigned long)g_scInstalled);
    d = ScAps(d, e, " kare="); d = ScApd(d, e, (unsigned long)g_scFrames);
    d = ScAps(d, e, " asama="); d = ScAps(d, e, g_scStage);
    *d = 0;
    lstrcpynW(g_crPath, g_dbgDirW, 320); lstrcatW(g_crPath, L"\\ImguimDemo_status.txt");
    ScNsWriteAll(g_crPath, b, (size_t)(d - b), false);
}
static void ScWaitBusy(unsigned long maxMs) {    // v8.6: oyun thread'i kareden ÇIKSIN
    DWORD t0 = GetTickCount();
    while (g_scBusy != 0) {
        if (GetTickCount() - t0 > maxMs) break;  // zaman aşımı: yine devam (best effort)
        Sleep(1);
    }
}
static void ScCrashReport(EXCEPTION_POINTERS* ep, const char* nereden) {
    if (InterlockedCompareExchange(&g_inCrash, 1, 0) != 0) return;  // yeniden giriş YOK
    char* d = g_crBuf; char* e = g_crBuf + sizeof g_crBuf - 2;
    unsigned long code = 0; uintptr_t ip = 0, sp = 0;
    unsigned long avType = 0xFFFFFFFF; uintptr_t avAddr = 0;
    EXCEPTION_RECORD* er = ep ? ep->ExceptionRecord : nullptr;
    CONTEXT* ctx = ep ? ep->ContextRecord : nullptr;
    if (er) {
        code = er->ExceptionCode;
        if (code == 0xC0000005 && er->NumberParameters >= 2) {
            avType = (unsigned long)er->ExceptionInformation[0];
            avAddr = (uintptr_t)er->ExceptionInformation[1];
        }
        if (ctx) {
#if defined(_WIN64)
            ip = ctx->Rip; sp = ctx->Rsp;
#else
            ip = ctx->Eip; sp = ctx->Esp;
#endif
        }
    }
    d = ScAps(d, e, "================ ImguimDemo COKUS RAPORU (v8.8) ================\r\n");
    d = ScAps(d, e, "Yer          : "); d = ScAps(d, e, nereden); d = ScAps(d, e, "\r\n");
    d = ScAps(d, e, "Zaman (tick) : "); d = ScApd(d, e, GetTickCount()); d = ScAps(d, e, " ms\r\n");
    d = ScAps(d, e, "Surec        : pid="); d = ScApd(d, e, GetCurrentProcessId());
    d = ScAps(d, e, " bit="); d = ScApd(d, e, (unsigned long)(sizeof(void*) * 8));
    d = ScAps(d, e, " DLL="); d = ScAps(d, e, g_selfName); d = ScAps(d, e, "\r\n");
    d = ScAps(d, e, "Istisna      : "); d = ScApx(d, e, code);
    d = ScAps(d, e, " — "); d = ScAps(d, e, ScExcName(code)); d = ScAps(d, e, "\r\n");
    if (code == 0xC0000005) {
        d = ScAps(d, e, "Erisim turu  : ");
        d = ScAps(d, e, avType == 0 ? "OKUMA (read)" : avType == 1 ? "YAZMA (write)" :
                      avType == 8 ? "CALISTIRMA (DEP)" : "?");
        d = ScAps(d, e, "   Hedef: "); d = ScApx(d, e, avAddr); d = ScAps(d, e, "\r\n");
    }
    if (ip) {
        d = ScAps(d, e, "Coken komut  : "); d = ScApx(d, e, ip);
        d = ScAps(d, e, " ("); d = ScModDescribe(d, e, ip);
        d = ScAps(d, e, ")   <<< SUCLU BOLGE\r\n");
    }
    if (ctx) {
#if defined(_WIN64)
        d = ScAps(d, e, "Yazmaclar    : RIP="); d = ScApx(d, e, ctx->Rip);
        d = ScAps(d, e, " RSP="); d = ScApx(d, e, ctx->Rsp);
        d = ScAps(d, e, " RBP="); d = ScApx(d, e, ctx->Rbp);
        d = ScAps(d, e, " RAX="); d = ScApx(d, e, ctx->Rax);
        d = ScAps(d, e, " RCX="); d = ScApx(d, e, ctx->Rcx);
        d = ScAps(d, e, " RDX="); d = ScApx(d, e, ctx->Rdx);
        d = ScAps(d, e, " R8="); d = ScApx(d, e, ctx->R8); d = ScAps(d, e, "\r\n");
#else
        d = ScAps(d, e, "Yazmaclar    : EIP="); d = ScApx(d, e, ctx->Eip);
        d = ScAps(d, e, " ESP="); d = ScApx(d, e, ctx->Esp);
        d = ScAps(d, e, " EBP="); d = ScApx(d, e, ctx->Ebp);
        d = ScAps(d, e, " EAX="); d = ScApx(d, e, ctx->Eax);
        d = ScAps(d, e, " EBX="); d = ScApx(d, e, ctx->Ebx);
        d = ScAps(d, e, " ECX="); d = ScApx(d, e, ctx->Ecx);
        d = ScAps(d, e, " EDX="); d = ScApx(d, e, ctx->Edx);
        d = ScAps(d, e, " ESI="); d = ScApx(d, e, ctx->Esi);
        d = ScAps(d, e, " EDI="); d = ScApx(d, e, ctx->Edi); d = ScAps(d, e, "\r\n");
#endif
        if (sp) {   // yığın taraması: modüle denk düşenler = çağrı zinciri adayları
            d = ScAps(d, e, "Yigin (modul-eslesenler = cagri zinciri):\r\n");
            for (int k = 0; k < 48 && d < e - 96; k++) {
                uintptr_t sa = sp + (uintptr_t)(k * (int)sizeof(void*));
                if (!ScCanRead(sa)) break;
                uintptr_t v = *(uintptr_t*)sa;
                if (ScModOf(v, nullptr)) {
                    d = ScAps(d, e, "    [sp+"); d = ScApd(d, e, (unsigned long)(k * sizeof(void*)));
                    d = ScAps(d, e, "] "); d = ScApx(d, e, v);
                    d = ScAps(d, e, " ("); d = ScModDescribe(d, e, v); d = ScAps(d, e, ")\r\n");
                }
            }
        }
    }
    d = ScAps(d, e, "Sahne durumu : mod="); d = ScAps(d, e, g_sceneMode ? "SAHNE" : "PENCERE");
    d = ScAps(d, e, " kanci="); d = ScApd(d, e, (unsigned long)g_scInstalled);
    d = ScAps(d, e, " kare="); d = ScApd(d, e, (unsigned long)g_scFrames);
    d = ScAps(d, e, " font="); d = ScAps(d, e, g_scFontTex ? "kurulu" : "YOK");
    d = ScAps(d, e, "\r\n");
    d = ScAps(d, e, "SON ASAMA    : \""); d = ScAps(d, e, g_scStage); d = ScAps(d, e, "\"\r\n");
    d = ScAps(d, e, "VEH isabet   : "); d = ScApd(d, e, (unsigned long)g_scVehHits);
    d = ScAps(d, e, " (DLL icindekiler)\r\n");
    d = ScAps(d, e, "====================================================================\r\n");
    d = ScAps(d, e, "Bu dosyayi + ImguimDemo_debug.txt (+ varsa ImguimDemo_crash.dmp)\r\n");
    d = ScAps(d, e, "gelistiriciye gonderin — cokusun NEDENI yukaridadir.\r\n");
    *d = 0;
    if (g_dbgDirOk) {           // 1) tam rapor
        lstrcpynW(g_crPath, g_dbgDirW, 320); lstrcatW(g_crPath, L"\\ImguimDemo_crash.txt");
        ScNsWriteAll(g_crPath, g_crBuf, (size_t)(d - g_crBuf), false);
    }
    {                           // 2) injector anında görsün: status.txt'ye CRASH satırı
        char sb[256]; char* s2 = sb; char* e2 = sb + sizeof sb - 2;
        s2 = ScAps(s2, e2, "CRASH "); s2 = ScApx(s2, e2, code);
        if (ip) { s2 = ScAps(s2, e2, " ip="); s2 = ScApx(s2, e2, ip);
                   s2 = ScAps(s2, e2, " ("); s2 = ScModDescribe(s2, e2, ip); s2 = ScAps(s2, e2, ")"); }
        s2 = ScAps(s2, e2, " asama="); s2 = ScAps(s2, e2, g_scStage);
        s2 = ScAps(s2, e2, " kare="); s2 = ScApd(s2, e2, (unsigned long)g_scFrames);
        s2 = ScAps(s2, e2, " — detay: ImguimDemo_crash.txt");
        *s2 = 0;
        if (g_dbgDirOk) {
            lstrcpynW(g_crPath, g_dbgDirW, 320); lstrcatW(g_crPath, L"\\ImguimDemo_status.txt");
            ScNsWriteAll(g_crPath, sb, (size_t)(s2 - sb), true);
        }
    }
    if (g_dbgF && g_dbgCsReady && TryEnterCriticalSection(&g_dbgCs)) {  // 3) debug'a satır
        fprintf(g_dbgF, "[COKUS] %s kod=0x%lX ip=%p asama=%s kare=%u (rapor: ImguimDemo_crash.txt)\n",
                nereden, code, (void*)ip, g_scStage, g_scFrames);
        fflush(g_dbgF);
        LeaveCriticalSection(&g_dbgCs);
    }
    ScWriteMiniDump();                                              // 4) minidump
    InterlockedExchange(&g_inCrash, 0);
}
static LONG NTAPI ScVeh(EXCEPTION_POINTERS* ep) {   // ilk şans — ASLA yutmaz
    if (!ep || !ep->ExceptionRecord) return EXCEPTION_CONTINUE_SEARCH;
    unsigned long c = ep->ExceptionRecord->ExceptionCode;
    if (c != 0xC0000005 && c != 0xC000001D && c != 0xC0000025 && c != 0xC0000094 &&
        c != 0xC0000096 && c != 0xC00000FD && c != 0xC0000374)
        return EXCEPTION_CONTINUE_SEARCH;          // oyunun sıradan istisnaları: sessiz
    uintptr_t ip = 0;
    if (ep->ContextRecord) {
#if defined(_WIN64)
        ip = ep->ContextRecord->Rip;
#else
        ip = ep->ContextRecord->Eip;
#endif
    }
    if (ip >= g_selfBase && ip < g_selfEnd) {      // ÇÖKÜŞ BİZİM DLL'İN İÇİNDE
        unsigned long h = (unsigned long)InterlockedIncrement(&g_scVehHits);
        if (InterlockedCompareExchange(&g_crashDone, 1, 0) == 0)
            ScCrashReport(ep, "VEH (ilk sira) — DLL'IMIZDE cokus");
        if (h >= 64 && g_sceneMode) {              // her karede çöküyor → bozuk sahne:
            g_sceneMode = false;                   // kendini kapat, oyunu kurtar
            InterlockedExchange(&g_scFallReq, 1);
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;          // asla yutmaz
}
static LONG WINAPI ScSuef(EXCEPTION_POINTERS* ep) { // son şans — süreç ölüyor
    if (InterlockedCompareExchange(&g_crashDone, 1, 0) == 0)
        ScCrashReport(ep, "SUEF — yakalanmamis cokus (surec kapaniyor)");
    if (g_prevSuef)
        return ((LONG (WINAPI*)(EXCEPTION_POINTERS*))g_prevSuef)(ep);
    return EXCEPTION_CONTINUE_SEARCH;
}
static void ScProbeDbgHelp() {                   // v8.6: minidump fn (render thread)
    static bool s_done = false;
    if (s_done) return;
    s_done = true;
    HMODULE h = LoadLibraryA("dbghelp.dll");     // DllMain içinde DEĞİL — burada güvenli
    if (h) {
        g_pMiniDump = (ScMiniDumpFn)(void*)GetProcAddress(h, "MiniDumpWriteDump");
        ScLog("[ATTACH] dbghelp hazir — cokusta ImguimDemo_crash.dmp yazilacak");
    } else {
        ScLog("[ATTACH] dbghelp yok — minidump ATLANIR (crash.txt yine yazilir)");
    }
}
static void ScDbgInit() {                        // DllMain ATTACH'ten İLK İŞ olarak
    InitializeCriticalSection(&g_dbgCs);
    g_dbgCsReady = true;
    wchar_t w[512];
    if (GetModuleFileNameW(g_hInstDll, w, 512)) {
        wchar_t* s = w, *last = nullptr;
        while (*s) { if (*s == L'\\' || *s == L'/') last = s; ++s; }
        if (last) *last = 0;
        lstrcpynW(g_dbgDirW, w, 310);
        g_dbgDirOk = true;
    }
    {   // DLL'in kendi adı + aralığı (raporda "suçlu bölge" çözümü için)
        char a[512];
        if (GetModuleFileNameA(g_hInstDll, a, 512)) {
            char* p = a, *last = nullptr;
            while (*p) { if (*p == '\\' || *p == '/') last = p; ++p; }
            lstrcpynA(g_selfName, last ? last + 1 : a, 60);
        }
        uintptr_t b = 0, sz = 0;
        ScModuleRange(g_hInstDll, &b, &sz);
        g_selfBase = b; g_selfEnd = b + sz;
    }
    ScLogOpen();
    ScLog("==== ImguimDemo SAHNE-DLL v8.8 — ALT-TAB KORUMASI + YARIM-KARE DOGRULAMA KALKANI ====");
    ScLog("[ATTACH] pid=%lu bit=%u dll=%s", (unsigned long)GetCurrentProcessId(),
          (unsigned)(sizeof(void*) * 8), g_selfName);
    ScLog("[ATTACH] dosyalar (DLL'IN yanina): ImguimDemo_debug.txt / _status.txt / cokusta _crash.txt + _crash.dmp");
    AddVectoredExceptionHandler(1, ScVeh);
    g_prevSuef = (void*)SetUnhandledExceptionFilter(ScSuef);
    ScLog("[ATTACH] VEH+SUEF kuruldu (onceki SUEF zinciri korunuyor)");
    ScModCacheAdd("exe", nullptr);               // çöküş raporunda modül+ofset çözümü
    ScModCacheAddSelf(g_selfName);
    ScModCacheAdd("d3d8.dll", "d3d8.dll");
    ScModCacheAdd("d3d9.dll", "d3d9.dll");
    ScModCacheAdd("d3d11.dll", "d3d11.dll");
    ScModCacheAdd("dxgi.dll", "dxgi.dll");
    ScModCacheAdd("kernel32.dll", "kernel32.dll");
    ScModCacheAdd("user32.dll", "user32.dll");
    ScModCacheAdd("gdi32.dll", "gdi32.dll");
    ScModCacheAdd("imm32.dll", "imm32.dll");
    ScModCacheAdd("ole32.dll", "ole32.dll");
    ScModCacheAdd("winmm.dll", "winmm.dll");
    g_scStage = "yuklendi";
    ScStatusHeartbeat();                         // status.txt hemen doğsun
}
static void ScDbgDetach() {                      // PROCESS_DETACH — zinciri geri ver
    if (g_dbgF && g_dbgCsReady && TryEnterCriticalSection(&g_dbgCs)) {
        fprintf(g_dbgF, "[SON] DLL kopariliyor (PROCESS_DETACH) — kare=%u", g_scFrames);
        fputc('\n', g_dbgF);
        fflush(g_dbgF);
        LeaveCriticalSection(&g_dbgCs);
    }
    if (g_prevSuef) SetUnhandledExceptionFilter((LPTOP_LEVEL_EXCEPTION_FILTER)g_prevSuef);
}

// OYUN EXE'sinin import tablosunda dllName var mı? (statik import = KESİN kanıt)
static bool ScExeImportsDll(const char* dllName) {
    uint8_t* base = (uint8_t*)GetModuleHandleA(nullptr);
    if (!base) return false;
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != 0x5A4D) return false;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    if (nt->Signature != 0x4550) return false;
    unsigned long rva = nt->OptionalHeader.DataDirectory[1].VirtualAddress;
    unsigned long siz = nt->OptionalHeader.DataDirectory[1].Size;
    if (!rva || !siz || rva >= nt->OptionalHeader.SizeOfImage) return false;
    size_t cnt = siz / sizeof(IMAGE_IMPORT_DESCRIPTOR);
    if (cnt > 2048) cnt = 2048;
    for (size_t i = 0; i < cnt; i++) {
        IMAGE_IMPORT_DESCRIPTOR* d = (IMAGE_IMPORT_DESCRIPTOR*)(base + rva + i * sizeof(IMAGE_IMPORT_DESCRIPTOR));
        if (!d->Name || d->Name >= nt->OptionalHeader.SizeOfImage) break;
        const char* a = (const char*)(base + d->Name);
        const char* b = dllName;
        while (*a && *b) {
            char ca = *a, cb = *b;
            if (ca >= 'A' && ca <= 'Z') ca += 32;
            if (cb >= 'A' && cb <= 'Z') cb += 32;
            if (ca != cb) break;
            ++a; ++b;
        }
        if (*a == 0 && *b == 0) return true;
    }
    return false;
}
// ---- v8.6: EXE-DESEN BULUCU (GfxApiFinder v1.4 "CreateDevice ppDevice arg") ---
// KULLANICININ TALEBİ: "hazır pointer koymuşsun — bulucu ile bulalım".
// HAZIR OFSET TABLOSU TAMAMEN KALDIRILDI (v8.5'e kadar metin2client.exe
// +sabit ofsetler vardı — farklı derlemede anlamsız). Yerine oyunun
// KENDİ CreateDevice çağrısının MAKİNE KODU taranır:
//   x86 : 68 <imm32>  = push &cihaz_globali  ...  ≤0x80 bayt içinde
//         FF 50..57 3C = call [reg+0x3C]  (IDirect3D8::CreateDevice = slot 15×4;
//         d3d9 → FF 50..57 40 = slot 16×4)
//   x64 : 48 8D xx <rel32> = lea r64,[rip+&global] ...  FF 5x 78 / 80 (slot×8)
// Bulunan imm32/lea hedefi = OYUNUN cihaz globalinin ADRESİ → her derlemede
// otomatik çalışır (metin2client.exe, metin2clientaa.exe, modifiye pack'ler).
static int ScCreateDeviceDisp() {                // CreateDevice vtable çağrı ofseti
#if defined(_WIN64)
    return g_scTab == &SC_D3D8 ? 0x78 : 0x80;    // slot 15/16 × 8 bayt
#else
    return g_scTab == &SC_D3D8 ? 0x3C : 0x40;    // slot 15/16 × 4 bayt
#endif
}
struct ScPatHit { uintptr_t slot; int disp; };
static ScPatHit g_scPat[16];
static int      g_scPatN = -1;                   // -1 = henüz taranmadı (önbellek)
static void ScPatAdd(uintptr_t slot, int disp) {
    for (int k = 0; k < g_scPatN; k++)
        if (g_scPat[k].slot == slot && g_scPat[k].disp == disp) return;
    if (g_scPatN < 16) {
        g_scPat[g_scPatN].slot = slot; g_scPat[g_scPatN].disp = disp;
        ++g_scPatN;
    }
}
static void ScScanCreateDevicePattern() {        // salt-oku: exe'nin KOD bölümleri
    g_scPatN = 0;
    uint8_t* base = (uint8_t*)GetModuleHandleA(nullptr);
    if (!base) return;
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != 0x5A4D) return;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    if (nt->Signature != 0x4550) return;
    IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    for (unsigned s = 0; s < nt->FileHeader.NumberOfSections; s++, sec++) {
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        uintptr_t sa = (uintptr_t)base + sec->VirtualAddress;
        uintptr_t se = sa + sec->Misc.VirtualSize;
        if (se <= sa) continue;
#if !defined(_WIN64)
        // x86: push imm32 + yakınında call [reg+disp8] (FF /2, mod=01)
        for (uintptr_t p = sa; p + 8 < se; p++) {
            if (*(uint8_t*)p != 0x68) continue;
            uintptr_t imm = (uintptr_t)*(uint32_t*)(p + 1);
            if (imm < 0x10000 || !ScCanRead(imm) || !ScCanRead(imm + 4)) continue;
            for (uintptr_t q = p + 5; q + 3 < se && q < p + 0x84; q++) {
                if (*(uint8_t*)q != 0xFF) continue;
                unsigned mm = *(uint8_t*)(q + 1);
                if ((mm & 0xF8) != 0x50) continue;      // mod=01, rm=reg → [reg+disp8]
                if (((mm >> 3) & 7) != 2) continue;     // /2 = CALL
                unsigned d = *(uint8_t*)(q + 2);
                if (d == 0x3C || d == 0x40) { ScPatAdd(imm, (int)d); break; }
            }
        }
#else
        // x64: lea r64,[rip+rel32] + yakınında call [reg+0x78/0x80] (disp8/32)
        for (uintptr_t p = sa; p + 7 < se; p++) {
            if (*(uint8_t*)p != 0x48 || *(uint8_t*)(p + 1) != 0x8D) continue;
            unsigned m = *(uint8_t*)(p + 2);
            if ((m & 0xC7) != 0x05) continue;           // mod=00 rm=101 → [rip+rel32]
            int32_t rel = *(int32_t*)(p + 3);
            uintptr_t tgt = p + 7 + (intptr_t)rel;
            if (tgt < 0x10000 || !ScCanRead(tgt) || !ScCanRead(tgt + 8)) continue;
            for (uintptr_t q = p + 7; q + 3 < se && q < p + 0x60; q++) {
                if (*(uint8_t*)q != 0xFF) continue;
                unsigned mm = *(uint8_t*)(q + 1);
                if (((mm >> 3) & 7) != 2) continue;     // /2 = CALL
                unsigned mod = mm & 0xC0;
                if (mod == 0x40) {
                    unsigned d = *(uint8_t*)(q + 2);
                    if (d == 0x78 || d == 0x80) { ScPatAdd(tgt, (int)d); break; }
                } else if (mod == 0x80) {
                    unsigned d = *(uint32_t*)(q + 2);
                    if (d == 0x78 || d == 0x80) { ScPatAdd(tgt, (int)d); break; }
                }
            }
        }
#endif
    }
}
// ---- v8.1: PROBE cihazı ("probe ile AYNI" doğrulaması — mt2hook v2.4) -------
// DLL kendi mini cihazını yaratır (gizli 1x1 pencere; HAL→REF→SW; software VP),
// GERÇEK BeginScene/EndScene/Clear/Reset/Present/CreateTexture adreslerini
// öğrenir, cihazı hemen serbest bırakır. Amaç: aday cihazın vtable SLOT
// DEĞERLERİNİ gerçek fonksiyon adresleriyle karşılaştırmak.
//   * Metin2'nin heap'e kopyalanmış vtable'ı slot değerleri aynı olduğu
//     için GEÇER (mt2hook.log: "EndScene=0x7ABEBCC0 (d3d8+0x4BCC0, probe ile AYNI)")
//   * IDirect3D8 fabrikası gibi sahte adaylar (vtable'ı dll içinde ama
//     slotları tesadüfen dll aralığına denk gelen) ASLA geçemez
// Probe başarısızsa (bazı sistemlerde mini cihaz kurulamayabilir) zayıf
// doğrulamaya (slot-değer aralığı) düşülür — yine v8.0'dan çok daha güvenli.
static bool ScProbeEnabled() {
    // v8.5 ÇÖKÜŞ DÜZELTMESİ: probe (mini D3D cihazı) varsayılan KAPALI.
    // Neden: SceneEnter BİZİM render thread'imizde çalışır; oyun kendi
    // thread'inde AKTİF render ederken ikinci bir cihaz yaratmak sarmalayıcı
    // d3d8.dll'lerde (NightTown pack'leri gibi) çapraz-thread yarış = ÇÖKÜŞ.
    // mt2hook v2.4'ün KANITLANMIŞ sistemi probe'suz çalışır: bilinen yol
    // tablosu + exe-desen tarama (ikisi de SALT OKUMA). IMOD_SCENE_PROBE=1
    // ile isteyen güçlü doğrulamayı açabilir (egzotik oyunlar).
    char v[8];
    return GetEnvironmentVariableA("IMOD_SCENE_PROBE", v, sizeof v) > 0;
}
static bool ScProbeCreate() {
    if (g_scProbeFor == g_scDllBase) return g_scProbeOk;   // v8.1: bu dll için zaten denendi (başarı VE başarısızlık önbelleklenir)
    if (!g_scDll || !g_scTab) return false;
    if (!ScProbeEnabled()) {
        static bool s_logged = false;
        if (!s_logged) {
            ScLog("[PROBE] devre disi (v8.5 — IMOD_SCENE_PROBE=1 ile acilir): zayif dogrulama (slot araligi) kullanilacak");
            s_logged = true;
        }
        g_scProbeOk = false;
        return false;                           // v8.5: probe YOK — salt-oku doğrulama
    }
    bool is8 = (g_scTab == &SC_D3D8);
    FARPROC fp = GetProcAddress(g_scDll, is8 ? "Direct3DCreate8" : "Direct3DCreate9");
    if (!fp) { ScLog("[PROBE] %s icinde olusturucu yok (GetProcAddress)", g_scTab->dllName); return false; }
    WNDCLASSW wcp = { 0, DefWindowProcW, 0, 0, g_hInstDll, nullptr, nullptr, nullptr, nullptr, L"IMODScProbe" };
    RegisterClassW(&wcp);                     // zaten kayıtlıysa sessizce başarısız — sorun değil
    HWND pw = CreateWindowExW(0, L"IMODScProbe", L"IMODScProbe", WS_POPUP,
                              -32000, -32000, 128, 128, nullptr, nullptr, g_hInstDll, nullptr);
    if (!pw) { ScLog("[PROBE] gizli pencere olusturulamadi"); return false; }
    ShowWindow(pw, SW_SHOWNOACTIVATE);   // bazı sürücüler (wine/llvmpipe) EŞLENMİŞ pencere ister
    void* d3d = ((void* (__stdcall*)(unsigned))fp)(is8 ? 220u : 32u);   // D3D_SDK_VERSION
    if (!d3d) { ScLog("[PROBE] Direct3DCreate8/9 null dondu"); DestroyWindow(pw); return false; }
    void* dev = nullptr;
    {
        unsigned char pp[64];
        for (int z = 0; z < 64; z++) pp[z] = 0;
        // D3DPRESENT_PARAMETERS ortak alanlar — mimariye göre ofsetler:
        //   x86 D3D8: Swap@20 hWnd@24 Win@28 | x86 D3D9: Swap@24 hWnd@28 Win@32
        //   x64 D3D8: (aynı)               | x64 D3D9: hWnd hizalama → Swap@24 hWnd@32 Win@40
        // BackBufferFormat=22 (X8R8G8B8 — bazı sürücüler 'unknown'ı reddeder),
        // Width/Height=4 (ortak ofset 0/4 — her iki API'de aynı)
#if defined(_WIN64)
        unsigned long swapOff = is8 ? 20 : 24, wndOff = is8 ? 24 : 32, winOff = is8 ? 28 : 40;
#else
        unsigned long swapOff = is8 ? 20 : 24, wndOff = is8 ? 24 : 28, winOff = is8 ? 28 : 32;
#endif
        *(unsigned long*)(pp + 0) = 4;                  // BackBufferWidth = 4
        *(unsigned long*)(pp + 4) = 4;                  // BackBufferHeight = 4
        *(unsigned long*)(pp + 8) = 22;                 // BackBufferFormat = X8R8G8B8
        *(unsigned long*)(pp + swapOff) = 1;            // SwapEffect = DISCARD
        *(HWND*)(pp + wndOff) = pw;
        *(unsigned long*)(pp + winOff) = 1;             // Windowed = TRUE
        int createSlot = is8 ? 15 : 16;                 // IDirect3D8/9::CreateDevice
        // NULLREF önce (GfxApiFinder probe yöntemi): donanım/GL bağlamı İSTEMEZ —
        // her iş parçacığında ve sürücüde çalışır; bize yalnız VTABLE gerekir
        static const unsigned long devTypes[4] = { 4 /*NULLREF*/, 1 /*HAL*/, 2 /*REF*/, 3 /*SW*/ };
        long hr = 0;
        for (int t = 0; t < 4 && !dev; t++)
            hr = ((long(__stdcall*)(void*, unsigned, unsigned long, HWND, unsigned long, void*, void**))
                  (*(void***)d3d)[createSlot])(d3d, 0, devTypes[t], pw, 0x20u /*SOFTWARE_VP*/, pp, &dev);
        if (!dev) ScLog("[PROBE] mini CreateDevice basarisiz hr=0x%lX (NULLREF/HAL/REF/SW)", hr);
    }
    bool ok = false;
    if (dev) {
        void** t = *(void***)dev;
        if (ScCanRead((uintptr_t)&t[g_scTab->Present])) {
            g_scProbe[0] = (uintptr_t)t[g_scTab->BeginScene];
            g_scProbe[1] = (uintptr_t)t[g_scTab->EndScene];
            g_scProbe[2] = (uintptr_t)t[g_scTab->Clear];
            g_scProbe[3] = (uintptr_t)t[g_scTab->Reset];
            g_scProbe[4] = (uintptr_t)t[g_scTab->Present];
            g_scProbe[5] = (uintptr_t)t[g_scTab->CreateTexture];
            ok = (g_scProbe[1] != 0 && g_scProbe[3] != 0);
        }
        if (ok)
            ScLog("[PROBE] mini cihaz kuruldu: EndScene=%p Reset=%p Present=%p — adaylar 'probe ile AYNI' kuraliyle dogrulanacak",
                  (void*)g_scProbe[1], (void*)g_scProbe[3], (void*)g_scProbe[4]);
        ((long(__stdcall*)(void*))(*(void***)dev)[2])(dev);    // Release
    }
    if (d3d) ((long(__stdcall*)(void*))(*(void***)d3d)[2])(d3d);
    DestroyWindow(pw);
    g_scProbeFor = g_scDllBase;
    g_scProbeOk = ok;
    if (!ok) ScLog("[PROBE] mini cihaz kurulamadi — zayif dogrulama (slot araligi) kullanilacak");
    return ok;
}
// ---- v8.1: aday doğrulama — vtable ADRESİNE değil SLOT DEĞERLERİNE bakılır --
// (Metin2'de gerçek cihazın vtable'ı HEAP'TE — dll içinde DEĞİL!)
static bool ScVtRead(uintptr_t p, uintptr_t* vtOut) {
    if (p < 0x10000) return false;
    if (!ScCanRead(p)) return false;
    uintptr_t vt = *(uintptr_t*)p;
    if (vt < 0x10000) return false;
    int mx = g_scTab->EndScene;
    if (g_scTab->Clear > mx) mx = g_scTab->Clear;
    if (g_scTab->CreateTexture > mx) mx = g_scTab->CreateTexture;
    if (g_scTab->SetPS > mx) mx = g_scTab->SetPS;          // v8.6: en yüksek denetlenen slot
    if (!ScCanRead(vt + (uintptr_t)mx * sizeof(void*))) return false;
    *vtOut = vt;
    return true;
}
static bool ScSlotsMatchProbe(uintptr_t vt) {
    if (!g_scProbeOk) return false;
    void** t = (void**)vt;
    return (uintptr_t)t[g_scTab->BeginScene]     == g_scProbe[0]
        && (uintptr_t)t[g_scTab->EndScene]       == g_scProbe[1]
        && (uintptr_t)t[g_scTab->Clear]          == g_scProbe[2]
        && (uintptr_t)t[g_scTab->Reset]          == g_scProbe[3]
        && (uintptr_t)t[g_scTab->Present]        == g_scProbe[4]
        && (uintptr_t)t[g_scTab->CreateTexture]  == g_scProbe[5];
}
static bool ScSlotsInDll(uintptr_t vt) {        // zayıf yedek (probe yoksa)
    void** t = (void**)vt;
    uintptr_t b = g_scDllBase, e = g_scDllBase + g_scDllSize;
    // v8.6: 6 slot yerine 12 — sahte adayların (IDirect3D8 fabrikası gibi
    // KISA vtable'lı nesneler) 16 girişlik tablolarından SONRAKI rastgele
    // rdata işaretçilerinin hepsinin dll aralığına düşmesi pratikte imkânsız
    const int idx[12] = { g_scTab->BeginScene, g_scTab->EndScene, g_scTab->Clear,
                          g_scTab->Reset, g_scTab->Present, g_scTab->CreateTexture,
                          g_scTab->GetTexture, g_scTab->SetTexture,
                          g_scTab->GetTSS, g_scTab->SetTSS,
                          g_scTab->DrawUP, g_scTab->SetPS };
    for (int i = 0; i < 12; i++) {
        uintptr_t v = (uintptr_t)t[idx[i]];
        if (v < b || v >= e) return false;
    }
    return true;
}
static long __stdcall ScEndScene(void* self);   // v8.5 ileri bildiriş (aşağıda tanımlı)
static int  ScFrameGuarded(void* dev);          // v8.6 ileri bildiriş (SEH korumalı ScFrame)
static void ScUnhookDev(void* dev);             // v8.6 ileri bildiriş (vtable geri koy)
static bool ScLooksLikeDevice(uintptr_t p) {
    uintptr_t vt = 0;
    if (!ScVtRead(p, &vt)) return false;
    // v8.5: zaten kancaladığımız cihaz GEÇERLİDİR (EndScene slot bizim
    // fonksiyonumuz) — bekçi/yeniden giriş yollarında kendimizi elemeyelim
    if (g_scInstalled && (uintptr_t)((void**)vt)[g_scTab->EndScene] == (uintptr_t)&ScEndScene)
        return true;
    if (ScSlotsMatchProbe(vt)) return true;     // KESİN doğrulama (mt2hook v2.4)
    if (g_scProbeOk) return false;              // probe varsa yalnız o geçerli
    return ScSlotsInDll(vt);                    // probe yoksa aralık doğrulaması
}
static bool ScIsD3dObjInDll(uintptr_t obj) {    // ms_lpd3 komşu testi (v8.0 korunur)
    if (obj < 0x10000 || !ScCanRead(obj)) return false;
    uintptr_t vt = *(uintptr_t*)obj;
    return vt >= g_scDllBase && vt < g_scDllBase + g_scDllSize;
}
// exe'nin yazılabilir bölgelerinde cihaz globali ara (mt2hook v2.4 "exe-desen")
static int ScScanDevice(uintptr_t* slotOut) {
    uintptr_t exeBase = 0, exeSize = 0;
    ScModuleRange(GetModuleHandleA(nullptr), &exeBase, &exeSize);
    if (!exeBase || !exeSize) return 0;
    int found = 0, bestMs = 0;
    uintptr_t best = 0, bestSlot = 0;
    static unsigned char buf[16384];              // 16 KB tarama tamponu
    uintptr_t addr = exeBase;
    MEMORY_BASIC_INFORMATION m;
    while (addr < exeBase + exeSize) {
        if (!VirtualQuery((void*)addr, &m, sizeof m)) break;
        uintptr_t next = (uintptr_t)m.BaseAddress + m.RegionSize;
        if (m.State == MEM_COMMIT && (m.Protect & (PAGE_READWRITE | PAGE_WRITECOPY)) &&
            !(m.Protect & (PAGE_GUARD | PAGE_NOACCESS))) {
            for (uintptr_t p = (uintptr_t)m.BaseAddress; p + 4 <= next; ) {
                size_t chunk = next - p;
                if (chunk > sizeof buf) chunk = sizeof buf;
                chunk &= ~(size_t)3;
                if (chunk < 4) break;
                memcpy(buf, (void*)p, chunk);     // bölge VirtualQuery ile doğrulandı
                for (size_t o = 0; o + 4 <= chunk; o += 4) {
                    uintptr_t v = *(uintptr_t*)(buf + o);
                    if (v < 0x10000) continue;
                    if (!ScLooksLikeDevice(v)) continue;
                    ++found;
                    uintptr_t slot = p + o;
                    bool ms = false;
                    if (slot >= 4 && ScCanRead(slot - 4)) {
                        uintptr_t nb = *(uintptr_t*)(slot - 4);   // komşu global
                        // ms_lpd3 bulgusu: komşu bir D3D arayüzü AMA cihaz değil
                        if (ScIsD3dObjInDll(nb) && *(uintptr_t*)nb != *(uintptr_t*)v) ms = true;
                    }
                    if (found <= 8) {
                        uintptr_t vt = *(uintptr_t*)v;
                        bool inDll = vt >= g_scDllBase && vt < g_scDllBase + g_scDllSize;
                        ScLog("[F] aday %d: [exe+0x%X] dev=%p vt=%p (%s) (komsu ms_lpd3: %s)",
                              found, (unsigned)(slot - exeBase), (void*)v, (void*)vt,
                              inDll ? "dll icinde" : "HEAP KOPYA", ms ? "EVET" : "hayir");
                    }
                    if (!best) { best = v; bestSlot = slot; }
                    if (ms && !bestMs) { best = v; bestSlot = slot; bestMs = 1; }
                }
                p += chunk;
            }
        }
        addr = next;
    }
    if (best) {
        *slotOut = bestSlot;
        ScLog("[F] ISARETCI YOLU: [exe+0x%X] = %s (exe-desen, otomatik) DOGRULANDI",
              (unsigned)(bestSlot - exeBase), g_scTab->ifName);
    }
    return found;
}

// ---- vtable çağrı kısayolları (COM: this ilk argüman — stdcall) -------------
static long ScSetRS(void* d, unsigned long st, unsigned long v) { return ((long(__stdcall*)(void*, unsigned long, unsigned long))(*(void***)d)[g_scTab->SetRenderState])(d, st, v); }
static long ScGetRS(void* d, unsigned long st, unsigned long* v) { return ((long(__stdcall*)(void*, unsigned long, unsigned long*))(*(void***)d)[g_scTab->GetRenderState])(d, st, v); }
static long ScSetTex(void* d, unsigned st, void* t) { return ((long(__stdcall*)(void*, unsigned, void*))(*(void***)d)[g_scTab->SetTexture])(d, st, t); }
// v8.5: hr döndürür — PURE cihazda Get* BAŞARISIZ olur ve çıkış değişkenine
// DOKUNMAZ; başarısız bir Get'in "eski değeri"ni geri koymak = çöp değerle
// SetTexture = ÇÖKÜŞ. Başarı durumunda döndürülen doku AddRef'lidir —
// kullanıp bırakmak (Release) ÇAĞIRANIN sorumluluğudur.
static long ScGetTexHR(void* d, unsigned st, void** out) {
    *out = nullptr;
    return ((long(__stdcall*)(void*, unsigned, void**))(*(void***)d)[g_scTab->GetTexture])(d, st, out);
}
static long ScSetTSS(void* d, unsigned st, unsigned long ty, unsigned long v) { return ((long(__stdcall*)(void*, unsigned, unsigned long, unsigned long))(*(void***)d)[g_scTab->SetTSS])(d, st, ty, v); }
static long ScGetTSS(void* d, unsigned st, unsigned long ty, unsigned long* v) { return ((long(__stdcall*)(void*, unsigned, unsigned long, unsigned long*))(*(void***)d)[g_scTab->GetTSS])(d, st, ty, v); }
static long ScSetVp(void* d, const void* vp) { return ((long(__stdcall*)(void*, const void*))(*(void***)d)[g_scTab->SetViewport])(d, vp); }
static long ScGetVp(void* d, void* vp) { return ((long(__stdcall*)(void*, void*))(*(void***)d)[g_scTab->GetViewport])(d, vp); }
static long ScDrawUP(void* d, unsigned long pt, unsigned n, const void* vtx, unsigned stride) { return ((long(__stdcall*)(void*, unsigned long, unsigned, const void*, unsigned))(*(void***)d)[g_scTab->DrawUP])(d, pt, n, vtx, stride); }
static long ScSetVS(void* d, unsigned long h) { return ((long(__stdcall*)(void*, unsigned long))(*(void***)d)[g_scTab->SetVS])(d, h); }
static long ScGetVS(void* d, unsigned long* h) { return ((long(__stdcall*)(void*, unsigned long*))(*(void***)d)[g_scTab->GetVS])(d, h); }
static long ScSetPS(void* d, unsigned long h) { return ((long(__stdcall*)(void*, unsigned long))(*(void***)d)[g_scTab->SetPS])(d, h); }
static long ScGetPS(void* d, unsigned long* h) { return ((long(__stdcall*)(void*, unsigned long*))(*(void***)d)[g_scTab->GetPS])(d, h); }
static long ScSetFVF9(void* d, unsigned long f) { return ((long(__stdcall*)(void*, unsigned long))(*(void***)d)[g_scTab->SetFVF])(d, f); }
static long ScGetFVF9(void* d, unsigned long* f) { return ((long(__stdcall*)(void*, unsigned long*))(*(void***)d)[g_scTab->GetFVF])(d, f); }

// ---- v8.8 — SAHNE bağlamını GÜVENLE YIK (çöküş sonrası) ----------------------
// Kare NewFrame..Render arasında YARIDA kalmış olabilir (çöküş kare ortasında
// yakalandı). Yarım kare açık kalmış bağlamda yeniden NewFrame çağırmak ImGui
// doğrulamasını PATLATIR: "Forgot to call Render() or EndFrame() at the end of
// the previous frame?" (imgui.cpp:10169 — kullanıcının ekranda gördüğü Abort/
// Retry/Ignore kutusu tam olarak buydu). Çöküş yakalandığı AN bağlam yıkılır;
// sahneye yeniden girilince (F9) ScFrame TAZE bağlam açar → kutu imkânsızlaşır.
static void ScCtxNukeRaw() {
    if (g_scCtx) {
        ImGui::SetCurrentContext(g_scCtx);
        ImGui::DestroyContext(g_scCtx);       // yarım kare de içinde temizlenir
        g_scCtx = nullptr;
    }
    if (g_scFontTex) {
        ((long(__stdcall*)(void*))(*(void***)g_scFontTex)[2])(g_scFontTex);   // Release
        g_scFontTex = nullptr;
    }
    g_scFrameOpen = 0;
}
#if defined(_MSC_VER)   // SEH korumalı: yıkımın kendisi de çökerse yakala (oyun yaşasın)
static void ScCtxNuke() {
    __try {
        ScCtxNukeRaw();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_scCtx = nullptr; g_scFontTex = nullptr; g_scFrameOpen = 0;
        ScLog("[COKUS] baglam yikimi sirasinda ikinci istisna — baglam birakildi (ilk cokus raporu gecerli)");
    }
}
#else
static void ScCtxNuke() { ScCtxNukeRaw(); }   // x86 MinGW: çökerse VEH raporlar
#endif

// ---- EndScene kancası (mt2hook v2.2/v2.4 dersleriyle) -----------------------
typedef long (__stdcall* ScFnEndScene)(void* self);
static bool ScPatchVt(void* dev);          // (aşağıda tanımlı — ileri bildirim)
static void ScFrame(void* dev);
static long __stdcall ScEndScene(void* self) {
    // COM stdcall: this YIĞINDA (x86+x64 aynı kural — mt2hook v2.2 düzeltmesi)
    if (g_scTab) {
        void** vt = *(void***)self;
        if ((uintptr_t)vt[g_scTab->EndScene] != (uintptr_t)&ScEndScene) {
            ScPatchVt(self);                       // yeni cihaz / slot geri döndü → yeniden yamala
            ScLog("[ES] YENI vtable yamalandi (kendini onarma — mt2hook v2.4)");
        }
        if (g_scFrames == 0) {                     // v8.1: ilk tetiklenme KANITI (mt2hook formatı)
            bool inDll = (uintptr_t)vt >= g_scDllBase && (uintptr_t)vt < g_scDllBase + g_scDllSize;
            ScLog("[ES] ILK CIHAZ: dev=%p vt=%p (%s) cagiran=%p",
                  self, (void*)vt, inDll ? "dll icinde" : "HEAP KOPYA", SC_RET());
        }
        if (g_sceneMode) {                         // F9 DIŞARIDA = kanca pasif
            if (InterlockedCompareExchange(&g_scBusy, 1, 0) == 0) {   // v8.1: gerçek giriş kilidi
                int gr = ScFrameGuarded(self);    // v8.6: SEH korumalı (MSVC/x64)
                if (gr) {                         // v8.6: çöküş YAKALANDI — oyun YAŞAR
                    // v8.8: kare YARIDA kalmıştır (NewFrame açık, Render/EndFrame
                    // ÇAĞRILAMADI). Bağlamı KİLİT HÂLÂ BİZDEYKEN yık — SceneShutdown
                    // ile çift yıkım yarışı olmaz (o busy'yi bekler); yeniden sahneye
                    // girilince TAZE bağlam açılır → NewFrame doğrulaması
                    // (imgui.cpp:10169 "Forgot to call Render()/EndFrame()") imkânsız.
                    ScCtxNuke();
                    g_sceneMode = false;          // kanca pasif
                    ScUnhookDev(self);            // vtable'ı HEMEN geri koy (bu thread'de güvenli)
                    InterlockedExchange(&g_scFallReq, 1);   // render thread → pencere modu
                }
                InterlockedExchange(&g_scBusy, 0);
            }
        }
        ++g_scFrames;
    }
    return ((ScFnEndScene)g_scOrig)(self);
}
static bool ScPatchVt(void* dev) {
    void** vt = *(void***)dev;
    if (!vt) return false;
    unsigned long oldp = 0;
    uintptr_t slot = (uintptr_t)&vt[g_scTab->EndScene];
    if (!VirtualProtect((void*)slot, sizeof(void*), PAGE_READWRITE, &oldp)) return false;
    if ((uintptr_t)vt[g_scTab->EndScene] != (uintptr_t)&ScEndScene) {
        g_scOrig = vt[g_scTab->EndScene];
        vt[g_scTab->EndScene] = (void*)&ScEndScene;
    }
    VirtualProtect((void*)slot, sizeof(void*), oldp, &oldp);
    g_scDev = dev;
    return true;
}
// v8.6: kanca GERİ İN — sahne çöktüğünde/kapanırken vtable'ı eski haline koy.
// (ÖNEMLİ SIRA DÜZELTMESİ: v8.5'te yıkım, oyun thread'i HÂLÂ ScFrame içinde
//  yken yapılırdı → g_scCtx serbest bellekte kullanılırdı → ÇÖKÜŞ. Artık
//  önce g_sceneMode=0 + ScWaitBusy, SONRA unhook, EN SON bağlam yıkımı.)
static void ScUnhookDev(void* dev) {
    if (!dev || !g_scTab) return;
    if (!ScCanRead((uintptr_t)dev)) return;
    void** vt = *(void***)dev;
    if (!vt) return;
    if ((uintptr_t)vt[g_scTab->EndScene] == (uintptr_t)&ScEndScene && g_scOrig) {
        unsigned long oldp = 0;
        if (VirtualProtect(&vt[g_scTab->EndScene], sizeof(void*), PAGE_READWRITE, &oldp)) {
            vt[g_scTab->EndScene] = g_scOrig;
            VirtualProtect(&vt[g_scTab->EndScene], sizeof(void*), oldp, &oldp);
        }
    }
    g_scInstalled = 0;
}
static void ScUnhook() { ScUnhookDev(g_scDev); }

// ============================================================================
// ---- v8.5 GİRDİ SİSTEMİ — mt2hook tarzı (OYUN PENCERESİNE DOKUNMA!) -------
// ÇÖKÜŞ DÜZELTMESİ: v8.1..v8.4 oyun penceresini ALT SINIFLIYORDU
// (SetWindowLongPtrW GWLP_WNDPROC + ImGui_ImplWin32_WndProcHandler). Konağın
// PENCERE iş parçacığı ile RENDER iş parçacığı farklıysa ImGui bağlamına iki
// iş parçacığından EŞZAMANLI erişim = yığın bozulması = Metin2'deki ÇÖKÜŞ.
// (mt2hook'ta alt sınıf yok — bu yüzden O çalışıyor.) v8.5'te:
//   * fare konumu : GetCursorPos + ScreenToClient (salt okuma)
//   * düğmeler    : GetAsyncKeyState
//   * klavye      : GetAsyncKeyState kenar algılama (Vk→ImGuiKey) + ToUnicode
//   * tekerlek    : BİZİM gizli pencerede RAW INPUT (RIDEV_INPUTSINK — yalnız
//                   İZLER, oyunun girdisini etkilemez); deltalar bir Long
//                   sayaçta birikir, ScFrame kendi karesinde boşaltır →
//                   ImGui'e yalnız TEK iş parçacığı (oyununki) dokunur.
// ============================================================================
static HWND  g_inWnd = nullptr;               // gizli raw-input penceresi (BİZİM thread)
static volatile LONG g_inWheel = 0;           // biriken tekerlek deltası (atomik)
static bool  g_inVkDown[256];                 // önceki karenin tuş durumu
static unsigned char g_inKb[256];             // ToUnicode için anlık klavye durumu

struct ScVkMap { int vk; ImGuiKey key; };
static const ScVkMap SC_VKMAP[] = {
    { VK_TAB, ImGuiKey_Tab }, { VK_LEFT, ImGuiKey_LeftArrow }, { VK_RIGHT, ImGuiKey_RightArrow },
    { VK_UP, ImGuiKey_UpArrow }, { VK_DOWN, ImGuiKey_DownArrow }, { VK_PRIOR, ImGuiKey_PageUp },
    { VK_NEXT, ImGuiKey_PageDown }, { VK_HOME, ImGuiKey_Home }, { VK_END, ImGuiKey_End },
    { VK_INSERT, ImGuiKey_Insert }, { VK_DELETE, ImGuiKey_Delete }, { VK_BACK, ImGuiKey_Backspace },
    { VK_SPACE, ImGuiKey_Space }, { VK_RETURN, ImGuiKey_Enter }, { VK_ESCAPE, ImGuiKey_Escape },
    { VK_OEM_1, ImGuiKey_Semicolon }, { VK_OEM_PLUS, ImGuiKey_Equal }, { VK_OEM_COMMA, ImGuiKey_Comma },
    { VK_OEM_MINUS, ImGuiKey_Minus }, { VK_OEM_PERIOD, ImGuiKey_Period }, { VK_OEM_2, ImGuiKey_Slash },
    { VK_OEM_3, ImGuiKey_GraveAccent }, { VK_OEM_4, ImGuiKey_LeftBracket }, { VK_OEM_5, ImGuiKey_Backslash },
    { VK_OEM_6, ImGuiKey_RightBracket }, { VK_OEM_7, ImGuiKey_Apostrophe },
    { VK_CAPITAL, ImGuiKey_CapsLock }, { VK_NUMLOCK, ImGuiKey_NumLock }, { VK_SCROLL, ImGuiKey_ScrollLock },
    { VK_PRINT, ImGuiKey_PrintScreen }, { VK_PAUSE, ImGuiKey_Pause },
    { VK_NUMPAD0, ImGuiKey_Keypad0 }, { VK_NUMPAD1, ImGuiKey_Keypad1 }, { VK_NUMPAD2, ImGuiKey_Keypad2 },
    { VK_NUMPAD3, ImGuiKey_Keypad3 }, { VK_NUMPAD4, ImGuiKey_Keypad4 }, { VK_NUMPAD5, ImGuiKey_Keypad5 },
    { VK_NUMPAD6, ImGuiKey_Keypad6 }, { VK_NUMPAD7, ImGuiKey_Keypad7 }, { VK_NUMPAD8, ImGuiKey_Keypad8 },
    { VK_NUMPAD9, ImGuiKey_Keypad9 }, { VK_DECIMAL, ImGuiKey_KeypadDecimal },
    { VK_DIVIDE, ImGuiKey_KeypadDivide }, { VK_MULTIPLY, ImGuiKey_KeypadMultiply },
    { VK_SUBTRACT, ImGuiKey_KeypadSubtract }, { VK_ADD, ImGuiKey_KeypadAdd },
    { VK_LSHIFT, ImGuiKey_LeftShift }, { VK_LCONTROL, ImGuiKey_LeftCtrl },
    { VK_LMENU, ImGuiKey_LeftAlt }, { VK_LWIN, ImGuiKey_LeftSuper },
    { VK_RSHIFT, ImGuiKey_RightShift }, { VK_RCONTROL, ImGuiKey_RightCtrl },
    { VK_RMENU, ImGuiKey_RightAlt }, { VK_RWIN, ImGuiKey_RightSuper },
    { VK_APPS, ImGuiKey_Menu },
};
static ImGuiKey ScVkToKey(int vk) {
    if (vk >= 'A' && vk <= 'Z') return (ImGuiKey)(ImGuiKey_A + (vk - 'A'));
    if (vk >= '0' && vk <= '9') return (ImGuiKey)(ImGuiKey_0 + (vk - '0'));
    if (vk >= VK_F1 && vk <= VK_F12) return (ImGuiKey)(ImGuiKey_F1 + (vk - VK_F1));
    for (const ScVkMap& m : SC_VKMAP) if (m.vk == vk) return m.key;
    return ImGuiKey_None;
}
// BİZİM gizli pencerenin proc'u — yalnız tekerlek deltası sayacına yazar;
// ImGui'e ASLA dokunmaz (pencere BİZİM render thread'imizde pompalanır)
static LRESULT WINAPI ScInWndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_INPUT) {
        unsigned char buf[64];
        UINT sz = sizeof buf;
        if (GetRawInputData((HRAWINPUT)l, RID_INPUT, buf, &sz, sizeof(RAWINPUTHEADER)) != (UINT)-1) {
            RAWINPUT* ri = (RAWINPUT*)buf;
            if (ri->header.dwType == RIM_TYPEMOUSE &&
                (ri->data.mouse.usButtonFlags & RI_MOUSE_WHEEL))
                InterlockedExchangeAdd(&g_inWheel, (LONG)(short)ri->data.mouse.usButtonData);
        }
    }
    return DefWindowProcW(h, m, w, l);
}
// render thread'inde çağrılır (SceneEnter/F9) — tekerlek alıcısını kurar;
// kurulum başarısızsa sahne ÇALIŞMAYA DEVAM EDER (tekerleksiz)
static bool ScInputInit() {
    if (g_inWnd) return true;
    WNDCLASSW wc = { 0, ScInWndProc, 0, 0, g_hInstDll, nullptr, nullptr, nullptr, nullptr, L"IMODScIn" };
    RegisterClassW(&wc);                       // zaten kayıtlıysa sessiz — sorun değil
    g_inWnd = CreateWindowExW(0, L"IMODScIn", L"IMODScIn", WS_POPUP,
                              -32000, -32000, 1, 1, nullptr, nullptr, g_hInstDll, nullptr);
    if (!g_inWnd) return false;
    RAWINPUTDEVICE rid;
    rid.usUsagePage = 0x01;                    // HID_USAGE_PAGE_GENERIC
    rid.usUsage = 0x02;                        // HID_USAGE_GENERIC_MOUSE
    rid.dwFlags = RIDEV_INPUTSINK;             // odak bizde olmasa da alır (yalnız izler)
    rid.hwndTarget = g_inWnd;
    return RegisterRawInputDevices(&rid, 1, sizeof(rid)) != 0;
}
// ScFrame içinden — OYUN thread'inde (bağlam g_scCtx aktif): tüm girdi
// salt-okuma API'lerinden toplanır; oyun penceresine mesaj YAZILMAZ
static void ScInputPoll() {
    ImGuiIO& io = ImGui::GetIO();
    POINT pt; GetCursorPos(&pt);
    if (g_scWnd) ScreenToClient(g_scWnd, &pt);
    io.AddMousePosEvent((float)pt.x, (float)pt.y);
    io.AddMouseButtonEvent(0, (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0);
    io.AddMouseButtonEvent(1, (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0);
    io.AddMouseButtonEvent(2, (GetAsyncKeyState(VK_MBUTTON) & 0x8000) != 0);
    LONG wl = InterlockedExchange(&g_inWheel, 0);          // birikimi boşalt (atomik)
    if (wl) io.AddMouseWheelEvent(0.0f, (float)wl / (float)WHEEL_DELTA);
    bool ctrl  = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    bool alt   = (GetAsyncKeyState(VK_MENU)    & 0x8000) != 0;
    bool shift = (GetAsyncKeyState(VK_SHIFT)   & 0x8000) != 0;
    bool super = (GetAsyncKeyState(VK_LWIN)    & 0x8000) != 0 ||
                 (GetAsyncKeyState(VK_RWIN)    & 0x8000) != 0;
    io.AddKeyEvent(ImGuiKey_ModCtrl, ctrl);
    io.AddKeyEvent(ImGuiKey_ModShift, shift);
    io.AddKeyEvent(ImGuiKey_ModAlt, alt);
    io.AddKeyEvent(ImGuiKey_ModSuper, super);
    for (int vk = 0; vk < 256; vk++)                        // 1. geçiş: anlık durum
        g_inKb[vk] = (GetAsyncKeyState(vk) & 0x8000) ? (unsigned char)0x80 : 0;
    for (int vk = 0; vk < 256; vk++) {                      // 2. geçiş: kenar algılama
        bool down = g_inKb[vk] != 0;
        if (down == g_inVkDown[vk]) continue;
        g_inVkDown[vk] = down;
        ImGuiKey ik = ScVkToKey(vk);
        if (ik == ImGuiKey_None) continue;
        io.AddKeyEvent(ik, down);
        // karakter üretimi: yalnız BASMA kenarında, düz (ctrl/alt'sız) tuşlarda
        if (down && !ctrl && !alt && !super) {
            wchar_t wb[8];                       // ToUnicode LPWSTR ister
            int n = ToUnicode(vk, MapVirtualKeyW(vk, MAPVK_VK_TO_VSC), g_inKb, wb, 8, 0);
            for (int q = 0; q < n && q < 8; q++)
                if (wb[q] >= ' ') io.AddInputCharacterUTF16((unsigned short)wb[q]);
        }
    }
}
static unsigned long ScArgb(unsigned int c) {   // ImGui 0xAABBGGRR → D3DCOLOR 0xAARRGGBB
    return ((c & 0xFF00FF00u)) | ((c & 0x00FF0000u) >> 16) | ((c & 0x000000FFu) << 16);
}
struct ScVtx { float x, y, z, rhw; unsigned long c; float u, v; };
struct ScVp  { unsigned long x, y, w, h; float z0, z1; };       // D3DVIEWPORT8/9 düzeni
struct ScLockedRect { long pitch; void* bits; };                // D3DLOCKED_RECT düzeni

static bool ScEnsureFont(void* dev) {
    if (g_scFontTex) return true;
    g_scStage = "font-kurulum";
    {   // v8.6: başarısızsa HER karede yeniden deneme YOK — 90 kare bekle
        // (v8.5'te CreateTexture her karede yeniden denenir + log yazılırdı:
        //  log seli + oyunda takılma)
        static unsigned s_nextTry = 0;
        if (g_scFrames < s_nextTry) return false;
        s_nextTry = g_scFrames + 90;
    }
    ImGui::SetCurrentContext(g_scCtx);
    ImGuiIO& io = ImGui::GetIO();
    unsigned char* px = nullptr; int w = 0, h = 0;
    io.Fonts->GetTexDataAsRGBA32(&px, &w, &h);
    if (!px || w <= 0 || h <= 0) return false;
    void* tex = nullptr;
    long hr = ((long(__stdcall*)(void*, unsigned, unsigned, unsigned, unsigned long, unsigned long, unsigned long, void**))
               (*(void***)dev)[g_scTab->CreateTexture])(dev, (unsigned)w, (unsigned)h, 1, 0, SC_FMT_ARGB, SC_POOL_MANAGED, &tex);
    if (hr != 0 || !tex) { ScLog("[FONT] CreateTexture basarisiz hr=0x%lX", hr); return false; }
    ScLockedRect lr = { 0, nullptr };
    hr = ((long(__stdcall*)(void*, unsigned, ScLockedRect*, const void*, unsigned long))
          (*(void***)tex)[g_scTab->TexLock])(tex, 0, &lr, nullptr, 0);
    if (hr == 0 && lr.bits) {
        for (int y = 0; y < h; y++) {          // RGBA → ARGB (R/B bayt takası)
            unsigned char* s = px + (size_t)y * w * 4;
            unsigned char* d = (unsigned char*)lr.bits + (size_t)y * lr.pitch;
            for (int x = 0; x < w; x++) {
                d[x*4+0] = s[x*4+2]; d[x*4+1] = s[x*4+1];
                d[x*4+2] = s[x*4+0]; d[x*4+3] = s[x*4+3];
            }
        }
        // v8.7 KÖK-NEDEN DÜZELTMESİ: IDirect3DTexture8::UnlockRect(UINT Level)
        // ABİ'sinde this+Level = 2 parametredir. v8.6'da YALNIZ this gönderiliyordu:
        //   * x86 stdcall → d3d8 "ret 8" yapar, biz 4 bayt iteriz → ESP +4 kayar
        //   * d3d8, yığından ÇÖP Level okur → d3d8.dll İÇİNDE erişim ihlali
        //     (MSVC x86 Release/FPO derlemesinde ÖLÜMCÜL — kullanıcı logundaki
        //      "CRASH 0xC0000005 ip=d3d8.dll+0x2E6CD asama=font-kurulum" tam olarak buydu;
        //      GCC/EBP-çerçeveli derlemede sessizce kapanan bir mayındı).
        ((long(__stdcall*)(void*, unsigned))(*(void***)tex)[g_scTab->TexUnlock])(tex, 0);
    } else {
        ScLog("[FONT] LockRect basarisiz hr=0x%lX (pikseller kopyalanmadi)", hr);   // v8.1
    }
    io.Fonts->SetTexID((ImTextureID)tex);
    g_scFontTex = tex;
    ScLog("[FONT] dokusu kuruldu %dx%d (MANAGED — Reset'e dayanikli)", w, h);
    return true;
}
static void ScDrawIm(void* dev, ImDrawData* dd) {
    if (!dd || !dd->Valid || !g_scFontTex) return;
    g_scStage = "cizim-durum-kaydet";
    // ---- 1) durumu KAYDET (v8.5: Get* DÖNÜŞ DEĞERİ DENETLENİR) ----
    // PURE cihazda (Metin2'de olası) tüm Get* çağrıları INVALIDCALL olur ve
    // ÇIKIŞ DEĞİŞKENİNE DOKUNMAZ — başarısız okunan durumu geri KOYMAK
    // (özellikle SetTexture(çöp_işaretçi)) ÇÖKÜŞTÜ. Başarısızsa o duruma hiç
    // dokunmayız; oyun kendi durumlarını her çizimde zaten yeniden kurar.
    unsigned long oZE=0,oZW=0,oAT=0,oAB=0,oSB=0,oDB=0,oCU=0,oLi=0;
    bool hZE=false,hZW=false,hAT=false,hAB=false,hSB=false,hDB=false,hCU=false,hLi=false;
    unsigned long ocop=0,oca1=0,oca2=0,oaop=0,oaa1=0,oaa2=0;
    bool hop=false,ha1=false,ha2=false,haop=false,hap1=false,hap2=false;
    unsigned long oVS=0,oPS=0,oFVF=0;
    bool hVS=false,hPS=false,hFVF=false;
    void* oTex0 = nullptr; bool hTex0 = false;
    ScVp oVp = { 0, 0, 0, 0, 0.0f, 1.0f }; bool hVp = false;
    hZE = ScGetRS(dev, SC_RS_ZENABLE, &oZE) == 0;     hZW = ScGetRS(dev, SC_RS_ZWRITE, &oZW) == 0;
    hAT = ScGetRS(dev, SC_RS_ALPHATEST, &oAT) == 0;   hAB = ScGetRS(dev, SC_RS_ALPHABLEND, &oAB) == 0;
    hSB = ScGetRS(dev, SC_RS_SRCBLEND, &oSB) == 0;    hDB = ScGetRS(dev, SC_RS_DESTBLEND, &oDB) == 0;
    hCU = ScGetRS(dev, SC_RS_CULLMODE, &oCU) == 0;    hLi = ScGetRS(dev, SC_RS_LIGHTING, &oLi) == 0;
    hop = ScGetTSS(dev, 0, SC_TSS_COLOROP, &ocop) == 0;    ha1 = ScGetTSS(dev, 0, SC_TSS_COLORARG1, &oca1) == 0;
    ha2 = ScGetTSS(dev, 0, SC_TSS_COLORARG2, &oca2) == 0;  haop = ScGetTSS(dev, 0, SC_TSS_ALPHAOP, &oaop) == 0;
    hap1 = ScGetTSS(dev, 0, SC_TSS_ALPHAARG1, &oaa1) == 0; hap2 = ScGetTSS(dev, 0, SC_TSS_ALPHAARG2, &oaa2) == 0;
    hTex0 = ScGetTexHR(dev, 0, &oTex0) == 0;
    hVS = ScGetVS(dev, &oVS) == 0; hPS = ScGetPS(dev, &oPS) == 0;
    if (g_scTab->GetFVF >= 0) hFVF = ScGetFVF9(dev, &oFVF) == 0;
    hVp = ScGetVp(dev, &oVp) == 0;
    // ---- 2) overlay durumu ----
    ScSetRS(dev, SC_RS_ZENABLE, 0);          ScSetRS(dev, SC_RS_ZWRITE, 0);
    ScSetRS(dev, SC_RS_ALPHATEST, 0);        ScSetRS(dev, SC_RS_ALPHABLEND, 1);
    ScSetRS(dev, SC_RS_SRCBLEND, SC_BLEND_SRCALPHA);
    ScSetRS(dev, SC_RS_DESTBLEND, SC_BLEND_INVSRCALPHA);
    ScSetRS(dev, SC_RS_CULLMODE, 1);         ScSetRS(dev, SC_RS_LIGHTING, 0);
    ScSetTex(dev, 0, g_scFontTex);
    ScSetTSS(dev, 0, SC_TSS_COLOROP, SC_TOP_MODULATE);
    ScSetTSS(dev, 0, SC_TSS_COLORARG1, SC_TA_TEXTURE);
    ScSetTSS(dev, 0, SC_TSS_COLORARG2, SC_TA_DIFFUSE);
    ScSetTSS(dev, 0, SC_TSS_ALPHAOP, SC_TOP_MODULATE);
    ScSetTSS(dev, 0, SC_TSS_ALPHAARG1, SC_TA_TEXTURE);
    ScSetTSS(dev, 0, SC_TSS_ALPHAARG2, SC_TA_DIFFUSE);
    ScSetPS(dev, 0);
    if (g_scTab->SetFVF >= 0) { ScSetVS(dev, 0); ScSetFVF9(dev, SC_FVF_TL); }
    else ScSetVS(dev, SC_FVF_TL);            // D3D8: FVF doğrudan SetVertexShader'a
    g_scStage = "cizim-DrawUP";
    // ---- 3) çiz (fixed-function TL — "kırmızı kutu" tekniğinin ImGui'li hali) ----
    for (int n = 0; n < dd->CmdListsCount; n++) {
        const ImDrawList* dl = dd->CmdLists[n];
        const ImDrawIdx* idx = dl->IdxBuffer.Data;
        const ImDrawVert* vtx = dl->VtxBuffer.Data;
        static std::vector<ScVtx> vbuf;
        vbuf.clear();
        int vstart = 0;
        for (int ci = 0; ci < (int)dl->CmdBuffer.size(); ci++) {
            const ImDrawCmd& c = dl->CmdBuffer[ci];
            if (c.UserCallback) { c.UserCallback(dl, &c); continue; }
            // v8.1: PENCERE KIRPMA = SetViewport (D3D8/9'da scissor YOK — klasik
            //      dx8 overlay tekniği; negatif kenarlar kırpılıp sınırlanır)
            long cx0 = (long)c.ClipRect.x, cy0 = (long)c.ClipRect.y;
            long cx1 = (long)c.ClipRect.z, cy1 = (long)c.ClipRect.w;
            if (cx1 > cx0 && cy1 > cy0 && c.ElemCount >= 3) {
                if (cx0 < 0) { cx1 += cx0; cx0 = 0; }
                if (cy0 < 0) { cy1 += cy0; cy0 = 0; }
                if (cx1 > 0 && cy1 > 0) {
                    ScVp vp = { (unsigned long)cx0, (unsigned long)cy0,
                                (unsigned long)cx1 - (unsigned long)cx0,
                                (unsigned long)cy1 - (unsigned long)cy0, 0.0f, 1.0f };
                    if (ScSetVp(dev, &vp) != 0) ScSetVp(dev, &oVp);   // sığmadıysa tam ekran
                    for (unsigned k = 0; k + 3 <= c.ElemCount; k += 3) {
                        for (int q = 0; q < 3; q++) {
                            const ImDrawVert& sv = vtx[idx[c.IdxOffset + k + q]];
                            ScVtx dv;
                            dv.x = sv.pos.x; dv.y = sv.pos.y; dv.z = 0.0f; dv.rhw = 1.0f;
                            dv.c = ScArgb(sv.col); dv.u = sv.uv.x; dv.v = sv.uv.y;
                            vbuf.push_back(dv);
                        }
                    }
                    // v8.5: DrawPrimitiveUP PARÇALI — D3D8'de çağrı başına
                    // üçgen sınırı (D3DMAXNUMPRIMITIVES=65535) + eski sürücü/
                    // sarmalayıcı tampon sınırları var; ImGui kareleri (geniş
                    // metin) kolayca aşar → ÇÖKÜŞ. 8192 üçgenlik dilimler.
                    unsigned triTotal = (unsigned)(vbuf.size() - (size_t)vstart) / 3;
                    const ScVtx* base = &vbuf[(size_t)vstart];
                    for (unsigned t0 = 0; t0 < triTotal; t0 += 8192) {
                        unsigned n = triTotal - t0; if (n > 8192) n = 8192;
                        long hr = ScDrawUP(dev, SC_PT_TRI, n, base + (size_t)t0 * 3, sizeof(ScVtx));
                        if (hr != 0 && g_scFrames < 90)
                            ScLog("[D] kare %u: DrawUP hr=0x%lX (parca %u/%u)", g_scFrames, hr, t0 / 8192 + 1, (triTotal + 8191) / 8192);
                    }
                }
            }
            vstart = (int)vbuf.size();
        }
    }
    g_scStage = "cizim-durum-geri-koy";
    // ---- 4) durumu GERİ KOY (v8.5: yalnız BAŞARIYLA okunanlar; doku referansı
    //          da düzgün bırakılır — v8.1'de her karede bir doku referansı
    //          SIZIYORDU: GetTexture AddRef'ler, biz Release etmiyorduk) ----
    if (hZE) ScSetRS(dev, SC_RS_ZENABLE, oZE);
    if (hZW) ScSetRS(dev, SC_RS_ZWRITE, oZW);
    if (hAT) ScSetRS(dev, SC_RS_ALPHATEST, oAT);
    if (hAB) ScSetRS(dev, SC_RS_ALPHABLEND, oAB);
    if (hSB) ScSetRS(dev, SC_RS_SRCBLEND, oSB);
    if (hDB) ScSetRS(dev, SC_RS_DESTBLEND, oDB);
    if (hCU) ScSetRS(dev, SC_RS_CULLMODE, oCU);
    if (hLi) ScSetRS(dev, SC_RS_LIGHTING, oLi);
    if (hop)  ScSetTSS(dev, 0, SC_TSS_COLOROP, ocop);
    if (ha1)  ScSetTSS(dev, 0, SC_TSS_COLORARG1, oca1);
    if (ha2)  ScSetTSS(dev, 0, SC_TSS_COLORARG2, oca2);
    if (haop) ScSetTSS(dev, 0, SC_TSS_ALPHAOP, oaop);
    if (hap1) ScSetTSS(dev, 0, SC_TSS_ALPHAARG1, oaa1);
    if (hap2) ScSetTSS(dev, 0, SC_TSS_ALPHAARG2, oaa2);
    if (hTex0 && oTex0) {
        ScSetTex(dev, 0, oTex0);             // cihaz kendi referansını alır...
        ((long(__stdcall*)(void*))(*(void***)oTex0)[2])(oTex0);   // ...bizimkini bırak (sızıntı yok)
    }
    if (hVS) ScSetVS(dev, oVS);
    if (hPS) ScSetPS(dev, oPS);
    if (g_scTab->SetFVF >= 0 && hFVF) ScSetFVF9(dev, oFVF);
    if (hVp) ScSetVp(dev, &oVp);
}
static void ScFrame(void* dev) {
    if (!g_scCtx) {
        g_scWnd = FindHostWnd();                 // oyunun ana penceresi (en büyük üst düzey)
        if (!g_scWnd) return;                    // pencere yok — bu kare atlanır
        g_scCtx = ImGui::CreateContext();
        ImGui::SetCurrentContext(g_scCtx);
        IMOD::SetupFonts();                      // fonts/ — DLL'İN yanında
        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        io.IniFilename = nullptr;
        io.MouseDrawCursor = false;              // oyun imleci zaten görünür
            __THEMECALL__
        // v8.5: ImGui_ImplWin32 KULLANILMAZ ve oyun penceresi ALT SINIFLANMAZ
        // (çapraz iş parçacığı çöküşü böyle kaldırıldı — bkz. ScInputPoll)
        ScLog("[GI] girdi: GetAsyncKeyState + raw-input tekerlek (mt2hook tarzi — alt sinif YOK)");
        g_scStage = "baglam-kuruldu";
    }
    ImGui::SetCurrentContext(g_scCtx);
    DWORD now = GetTickCount();
    float dt = g_scTLast ? (now - g_scTLast) / 1000.0f : 0.016f;
    if (dt > 0.25f) dt = 0.25f;
    g_scTLast = now;
    {   RECT rc;
        // v8.5: minimize/geçersiz istemci → kare ATLANIR (DisplaySize=0 ile
        // NewFrame'e girmek ImGui doğrulamasını/bozuk kareyi davet eder)
        if (!g_scWnd || !GetClientRect(g_scWnd, &rc) || rc.right - rc.left <= 0 || rc.bottom - rc.top <= 0)
            return;
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2((float)(rc.right - rc.left), (float)(rc.bottom - rc.top));
        io.DeltaTime = dt > 0.0f ? dt : (1.0f / 60.0f);   // v8.6: NewFrame doğrulaması
    }
    g_scStage = "girdi";
    ScInputPoll();                               // v8.5: girdi — OYUN thread'inde, güvenli
    g_scStage = "NewFrame";
    if (g_scFrameOpen) {                         // v8.8: önceki kare KAPANMAMIŞSA kapat —
        ImGui::EndFrame();                       // NewFrame'teki "Forgot to call Render()/
        g_scFrameOpen = 0;                       // EndFrame()" doğrulamasını ÖNLER
        ScLog("[SAHNE] yarida kalmis kare EndFrame ile kapatildi (dogrulama onlendi)");
    }
    ImGui::NewFrame();
    g_scFrameOpen = 1;
    IMOD::App* app = IMOD::g_app;
    if (app) app->Floating = true;               // formlar SAHNEDE yüzen pencereler
    g_scStage = "form-cizim";
    int vis = 0;
    if (app) for (auto* f : app->Forms) {
        if (!f->Visible) continue;
        if (!f->Loaded) { f->OnLoad(); f->Loaded = true; }
        f->TickTimers(dt);
        f->Render();
        ++vis;
    }
    g_scStage = "ImGui-Render";
    ImGui::Render();
    g_scFrameOpen = 0;                           // v8.8: kare kapandı (Render = EndFrame + çizim verisi)
    if (vis > 0) {
        if (!g_scFontTex) ScEnsureFont(dev);
        g_scStage = g_scFontTex ? "cizim" : "font-bekleniyor";
        if (g_scFontTex) ScDrawIm(dev, ImGui::GetDrawData());
    }
    if (g_scVisLast != vis && (g_scFrames < 12 || vis == 0))
        ScLog("[SAHNE] formlar=%d (kare %u)", vis, g_scFrames);
    g_scVisLast = vis;
    // v8.1: kalp atışı kare VE zaman tabanlı (mt2hook [HB] gibi — düşük fps'te de çalışır)
    static DWORD s_hbT = 0;
    if (!s_hbT) s_hbT = now;
    if (g_scFrames == 300 || g_scFrames == 900 || (g_scFrames > 0 && g_scFrames % 3000 == 0) ||
        (s_hbT && now - s_hbT > 5000)) {
        ScLog("[HB] kare=%u formlar=%d asama=%s (kanca yerinde, sahne cizimi suruyor)",
              g_scFrames, vis, g_scStage);
        s_hbT = now;
    }
}

// ---- v8.6: SEH KORUMASI — sahne çöküşünü YAKALA, oyunu KURTAR -----------------
// MSVC (+ x64 MinGW-SEH): ScFrame içindeki çöküş __except'e düşer → rapor
// yazılır (ImguimDemo_crash.txt) + kanca iner + formlar PENCERE moduna geçer
// → OYUN ÇALIŞMAYA DEVAM EDER ("sahnede çöküyordu" artık çökmez; NEDENİ
// raporda yazar — kullanıcı talebi: "neden çöktüğünü .txt ile atsın").
// x86 MinGW (SEH sözdizimi yok): korumasız çağrı — çöküşü VEH raporlar.
#if defined(_MSC_VER)   // __try/__except yalnız MSVC'de (GCC/MinGW: VEH raporlar)
static int ScCrashFilter(EXCEPTION_POINTERS* ep) {
    ScCrashReport(ep, "SAHNE KORUMASI (SEH) — ScFrame icinde cokus yakalandi, oyun kurtariliyor");
    return EXCEPTION_EXECUTE_HANDLER;            // yakala: oyun yaşasın
}
static int ScFrameGuarded(void* dev) {
    __try {
        ScFrame(dev);
        return 0;
    } __except (ScCrashFilter(GetExceptionInformation())) {
        return 1;
    }
}
#else
static int ScFrameGuarded(void* dev) {           // x86 MinGW: VEH raporlar
    ScFrame(dev);
    return 0;
}
#endif

// ---- v8.1: SAHNE BEKÇİSİ -----------------------------------------------------
// İki görevi vardır (render döngüsünden ~700 ms'de bir çağrılır):
//   1) KANCA SESSİZ Mİ? Kuruldu ama EndScene gelmiyorsa önce cihaz globalini
//      YENİDEN okur (oyun cihazı yeniden doğurmuş olabilir → yeni vtable'ı
//      yamalar); 15 sn boyunca hiç ilerleme yoksa formlar pencere moduna
//      DÖNER — v8.0'daki "form sessizce kayboldu" senaryosu imkânsızlaşır.
//   2) kalp atışı: her 5 sn'de kare sayacı ImguimDemo_debug.txt'ye düşer ([HB]).
// Döndürür: 0 = sorun yok / 1 = yeni cihaz yamalandı (süre yeniden başlar)
//           2 = SESSİZLİK — çağıran pencere moduna dönmeli
static void ScWatchKick() {              // kurulum/F9 anında saat sıfırlanır
    g_scWatchFrames = g_scFrames;
    g_scWatchT = GetTickCount();
    g_scFellBack = false;
}
static int ScWatchRecheck() {
    if (!g_sceneMode || !g_scInstalled || g_scenePending) return 0;
    DWORD now = GetTickCount();
    if (g_scFrames != g_scWatchFrames) {          // kanca ATIYOR — her şey yolunda
        g_scWatchFrames = g_scFrames;
        g_scWatchT = now;
        return 0;
    }
    if (now - g_scWatchT < 700) return 0;         // henüz bekle
    // sessizlik: cihaz globali değişmiş mi? (yeni cihaz → yeni vtable kopyası)
    if (g_scSlotAddr && ScCanRead(g_scSlotAddr)) {
        uintptr_t dv = *(uintptr_t*)g_scSlotAddr;
        if (dv && (void*)dv != g_scDev && ScLooksLikeDevice(dv)) {
            ScLog("[BEKCI] cihaz degismis: %p -> %p — yeni vtable yamalaniyor", g_scDev, (void*)dv);
            if (ScPatchVt((void*)dv)) {
                ScWatchKick();
                return 1;                          // yeni cihaza süre tanı
            }
        }
    }
    // v8.8 ALT-TAB DÜZELTMESİ: oyun penceresi ARKA PLANDA mı? (alt-tab /
    // minimize / başka uygulama önde) → oyunun render döngüsü DURUR, kancaya
    // kare gelmez; sessizlik NORMALDİR. v8.7'de bu durum 15 sn sonra yanlışlıkla
    // PENCERE moduna düşürüyordu ("alt-tab yapınca sanki F9'a basmışım sahneden
    // çıkıyor" hatası). Artık sayaç tazelenir, SAHNE modu KORUNUR — oyuna dönünce
    // çizim KENDİLİĞİNDEN sürer (F9 GEREKMEZ). Pencere moduna düşüş yalnız oyun
    // ÖN PLANDA ve kanca GERÇEKTEN sessizse (gerçek arıza) gerçekleşir.
    if (g_scWnd && !IsWindow(g_scWnd)) g_scWnd = FindHostWnd();   // pencere yeniden doğmuş olabilir
    bool arka = true;                            // pencere hiç yoksa: geçiş var say — bekle
    if (g_scWnd && IsWindow(g_scWnd)) {
        HWND fg = GetForegroundWindow();
        arka = IsIconic(g_scWnd) || !fg || fg != g_scWnd;
    }
    static bool s_arkaLog = false;               // geçişi BİR kez logla (log seli yok)
    if (arka) {
        if (!s_arkaLog) {
            ScLog("[BEKCI] oyun arka planda (alt-tab/kucuk) — sessizlik NORMAL, sahne modu KORUNUYOR");
            s_arkaLog = true;
        }
        g_scWatchT = now;                        // sessizlik beklendik — sayacı tazele
        return 0;
    }
    s_arkaLog = false;
    if (now - g_scWatchT > 15000) return 2;        // 15 sn'dir kımıldamıyor (ön planda!)
    return 0;
}

// ---- kurulum / kapatma (render iş parçacığından çağrılır) -------------------
static bool SceneEnter() {
    if (g_scInstalled) { ScWatchKick(); return true; }   // v8.1: kanca yerinde (F9 dönüşleri)
    ScLogOpen();
    ScProbeDbgHelp();                             // v8.6: minidump için dbghelp (bir kez)
    ScLog("[SAHNE v8.8] Panel: SCENE — sahne yukleyici baslatiliyor (lpd3d gibi; cokus adli bilimi aktif)");
    const ScApiTable* tabs[2] = { &SC_D3D8, &SC_D3D9 };
    HMODULE dlls[2] = { GetModuleHandleA("d3d8.dll"), GetModuleHandleA("d3d9.dll") };
    {
        char ln[128];
        int o2 = 0;
        o2 += _snprintf(ln + o2, 100, "Yuklu grafik DLL'leri : ");
        if (dlls[0]) o2 += _snprintf(ln + o2, 60, "D3D8 ");
        if (dlls[1]) o2 += _snprintf(ln + o2, 60, "D3D9");
        ScLog("%s", ln);
    }
    int pick = -1;
    for (int i = 0; i < 2; i++) {
        if (!dlls[i]) continue;
        g_scTab = tabs[i]; g_scDll = dlls[i];
        ScModuleRange(dlls[i], &g_scDllBase, &g_scDllSize);
        if (!g_scDllBase) { g_scTab = nullptr; g_scDll = nullptr; continue; }
        bool imp = ScExeImportsDll(tabs[i]->dllName);
        ScLog("Oyun exe importu : %s %s", tabs[i]->dllName,
              imp ? "(KESIN kanit — statik import)" : "(exe importunda YOK)");
        ScProbeCreate();                          // v8.1: "probe ile AYNI" doğrulaması
        // v8.6-1) EXE-DESEN (GfxApiFinder v1.4 "CreateDevice ppDevice arg" —
        //          HAZIR OFSET YOK: oyunun CreateDevice çağrısının makine kodu
        //          taranır, cihaz globalinin adresi OTOMATİK bulunur)
        g_scStage = "exe-desen-arama";
        if (g_scPatN < 0) ScScanCreateDevicePattern();
        if (g_scPatN > 0) {
            int wantDisp = ScCreateDeviceDisp();
            int bos = 0, gecersiz = 0, kullanilan = 0;
            for (int k = 0; k < g_scPatN; k++) {
                if (g_scPat[k].disp != wantDisp) continue;
                if (!ScCanRead(g_scPat[k].slot)) continue;
                uintptr_t dv2 = *(uintptr_t*)g_scPat[k].slot;
                if (k < 8) ScLog("[F] exe-desen aday %d: [0x%X] deger=%p", k + 1,
                                 (unsigned)g_scPat[k].slot, (void*)dv2);
                if (dv2 && ScLooksLikeDevice(dv2)) {
                    ScLog("[F] ISARETCI YOLU: [0x%X] (exe-desen — CreateDevice ppDevice arg; HAZIR OFSET YOK)",
                          (unsigned)g_scPat[k].slot);
                    g_scSlotAddr = g_scPat[k].slot;
                    pick = i; kullanilan = 1;
                    break;
                }
                if (!dv2) bos++;
                else gecersiz++;
            }
            if (kullanilan) break;
            if (bos > 0 && gecersiz == 0) {
                // cihaz globali bulundu ama HENÜZ boş → oyun cihazı doğuracak:
                // taramaya gerek yok — 500 ms sonra tekrar dene (10 deneme hakkı)
                static int s_bosBekleme = 0;
                if (++s_bosBekleme <= 10) {
                    ScLog("[F] exe-desen: cihaz globali VAR ama degeri henuz bos (erken enjekte) — bekleniyor (%d/10)",
                          s_bosBekleme);
                    g_scTab = nullptr; g_scDll = nullptr; g_scDllBase = g_scDllSize = 0;
                    return false;
                }
                ScLog("[F] exe-desen 10 denemede hep bos — bellek taramasina geciliyor");
            } else if (gecersiz > 0) {
                ScLog("[F] exe-desen adaylari gecersiz — bellek taramasina geciliyor");
            }
        } else {
            ScLog("[F] exe-desen bulunamadi (push+CreateDevice cagrisi) — bellek taramasina geciliyor");
        }
        // v8.6-2) bellek taraması (yedek: slot-değeri doğrulaması + ms_lpd3 tercihi)
        uintptr_t slot = 0;
        int n = ScScanDevice(&slot);
        if (n > 0) { pick = i; g_scSlotAddr = slot; break; }
        ScLog("[F] %s icin cihaz adayi yok (bellek taramasi)", tabs[i]->dllName);
        g_scTab = nullptr; g_scDll = nullptr; g_scDllBase = g_scDllSize = 0;
    }
    if (pick < 0) {
        ScLog("Tespit edilen API     : YOK — D3D8/D3D9 cihazi bulunamadi");
        ScLog("                       (DLL erken enjekte edilmis olabilir — tekrar denenecek)");
        return false;
    }
    ScLog("Tespit edilen API     : %s (%s)", g_scTab->dllName, g_scTab->ifName);
    uintptr_t devVal = *(uintptr_t*)g_scSlotAddr;    // cihaz globalini TAZE oku
    if (!devVal || !ScLooksLikeDevice(devVal)) {
        ScLog("cihaz globali gecersiz kaldi — tekrar denenecek");
        g_scTab = nullptr; g_scDll = nullptr; g_scDllBase = g_scDllSize = 0;
        return false;
    }
    if (!ScPatchVt((void*)devVal)) {
        ScLog("vtable yamasi basarisiz");
        g_scTab = nullptr; g_scDll = nullptr; g_scDllBase = g_scDllSize = 0;
        return false;
    }
    g_scInstalled = 1;
    {
        uintptr_t vt = *(uintptr_t*)devVal;
        bool inDll = vt >= g_scDllBase && vt < g_scDllBase + g_scDllSize;
        ScLog("EndScene kancasi AKTIF : %s+0x%X (orig=%p vt=%p %s) — formlar oyunun sahesinde cizilecek",
              g_scTab->dllName, (unsigned)((uintptr_t)g_scOrig - g_scDllBase), g_scOrig,
              (void*)vt, inDll ? "[dll vtable]" : "[HEAP KOPYA vtable — Metin2 durumu]");
    }
    // v8.5: tekerlek raw-input alıcısı — BİZİM thread'te (burası render thread);
    // kurulamazsa sahne çalışmaya devam eder (tekerleksiz — log bildirir)
    if (!ScInputInit())
        ScLog("[GI] raw-input tekerlek kurulamadi — tekerlek YOK, diger girdi calisir");
    ScWatchKick();                                 // v8.1: sessizlik bekçisi başlar
    g_scStage = "kanca-kurulu";
    ScStatusHeartbeat();
    return true;
}
static void SceneShutdown() {
    if (!g_scTab) return;
    g_sceneMode = false;                      // v8.6: ÖNCE pasif — yeni kare girmesin
    ScWaitBusy(2000);                         // v8.6: içerideki kare bitsin (yıkım yarışı YOK)
    // v8.8: oyun thread'i karede TAKILDIYSA (ör. form olay işleyicisinde açık
    // MessageBox) 2 sn sonra bile busy düşmez. Bağlamı/dokuyu oyun thread'inin
    // AYAKLARI ALTINDAN yıkmak use-after-free çöküşü olur (oyun thread'i kareye
    // döner, bağlam artık serbest bellektedir). Bilinçli BIRAKILIR: tek seferlik,
    // zararsız sızıntı; sahne yeniden kurulursa ScFrame TAZE bağlam açar.
    bool takildi = (g_scBusy != 0);
    if (takildi) ScLog("[SON] oyun thread'i hala karede — baglam bilincli birakildi (cift yikim YOK)");
    ScUnhook();                               // v8.6: vtable'ı eski haline getir
    // v8.5: artık oyun penceresi alt sınıfı YOK — yalnız kendi gizli
    // raw-input pencereimizi yıkıyoruz (BİZİM thread'te yaratıldı, burası da
    // render thread → güvenli)
    if (g_inWnd) { DestroyWindow(g_inWnd); g_inWnd = nullptr; }
    if (!takildi) {
        if (g_scFontTex) {                    // v8.1: font dokusunu bırak (yeniden girilebilirlik)
            ((long(__stdcall*)(void*))(*(void***)g_scFontTex)[2])(g_scFontTex);
            g_scFontTex = nullptr;
        }
        if (g_scCtx) { ImGui::SetCurrentContext(g_scCtx); ImGui::DestroyContext(g_scCtx); g_scCtx = nullptr; }
    } else {
        g_scCtx = nullptr;                    // sahiplik bırak — YIKMA (kullanan var)
        g_scFontTex = nullptr;
        g_scFrameOpen = 0;
    }
    ScLog("[SON] sahne kapatildi (kare=%u)", g_scFrames);
    // v8.1: durumu sıfırla — imod_stop/imod_start sonrası yeniden kurulabilsin
    g_scInstalled = 0; g_scDev = nullptr; g_scOrig = nullptr;
    g_scFrames = 0; g_scTLast = 0; g_scVisLast = -1;
}
)SCENEBLK";

// v8.0 — F9 gövdesi (SCENE tasarımı): SAHNE <-> DIŞARIDA geçişi
static const char* kF9Scene = R"F9S(
            // v8.0 — F9: SAHNE <-> DISARIDA (yalniz "Panel: SCENE" DLL'lerinde)
            if (g_sceneMode) {
                // ---- SAHNE -> DISARIDA: formlar oyunun sahesinden CIKAR,
                //      bagimsiz pencereler olarak acilir (Panel: YOK mimarisi)
                g_sceneMode = false;
                g_scenePending = 0;
                ScWaitBusy(500);                    // v8.6: oyun thread'i kareden çıksın (çift-thread form yarışı YOK)
                if (IMOD::g_app) IMOD::g_app->Floating = false;
                if (!BkGlobalReady()) CreateDevice();   // v8.4: kendi pencere cihazi (backend'e gore; sahne modunda ertelenmisti)
                for (auto* hh : g_hosts)
                    if (hh->hwnd && !IsWindowVisible(hh->hwnd) && hh->form->Visible)
                        ShowWindow(hh->hwnd, SW_SHOW);
                ScLog("[F9] mod=DISARIDA — formlar bagimsiz pencerelerde (Panel: YOK mimarisi)");
            } else {
                // ---- DISARIDA -> SAHNE: pencereler gizlenir, formlar OYUNUN
                //      KENDI sahesinde cizilmeye baslar (EndScene kancasi)
                g_scenePending = 0;
                for (auto* hh : g_hosts)
                    if (hh->hwnd && IsWindowVisible(hh->hwnd))
                        ShowWindow(hh->hwnd, SW_HIDE);
                if (SceneEnter()) {
                    g_sceneMode = true;
                    ScLog("[F9] mod=SAHNE — formlar oyunun sahesinde (lpd3d gibi)");
                } else {
                    for (auto* hh : g_hosts)        // kurulum basarisiz -> geri ac
                        if (hh->hwnd && hh->form->Visible && !IsWindowVisible(hh->hwnd))
                            ShowWindow(hh->hwnd, SW_SHOW);
                    ScLog("[F9] SAHNE kurulamadi — pencereler acik kaldi (ImguimDemo_debug.txt'ye bakin)");
                }
            }
)F9S";

// v8.0 — sahne bekleyici (cihaz dogana kadar 500 ms'de bir; 20 sn sonra vazgecer)
static const char* kScenePend = R"SPD(        // v8.0/v8.1: SAHNE bekleniyor — oyunun cihazi dogdu mu? (500 ms'de bir)
        if (g_scenePending) {
            static DWORD s_tryT = 0;
            DWORD nowT = GetTickCount();
            if (nowT - s_tryT > 500) {
                s_tryT = nowT;
                if (SceneEnter()) g_scenePending = 0;
                else if (nowT - g_sceneT0 > 20000) {
                    g_scenePending = 0;
                    g_sceneMode = false;
                    if (!BkGlobalReady()) CreateDevice();   // v8.4: backend'e gore
                    ScLog("[SAHNE] 20 sn icinde cihaz bulunamadi — pencere moduna donuldu");
                }
            }
            if (g_scenePending) { Sleep(15); continue; }   // formlar askida — pencere de sahne de yok
        }
        // v8.1: SAHNE BEKÇİSİ — kanca kuruldu AMA sessiz kalırsa:
        //   * cihaz globali değişmişse yeni vtable'ı yamala (kanca düşmez)
        //   * 15 sn'dir hiç tetiklenmiyorsa formları PENCERE modına taşı —
        //     form KAYBOLMAZ (v8.0'daki "ikinci F9'da form kayboldu" düzeltmesi)
        // v8.5: sahne modundan herhangi bir düşüşte (F9/bekçi/ilk-kare hatası)
        // DLL'in KENDİ pencere cihazını yalnız RENDER THREAD kurar — oyun
        // thread'inden cihaz yaratmak yasak (çöküş kaynağıydı)
        if (!g_sceneMode && !BkGlobalReady()) CreateDevice();
        if (g_sceneMode && g_scInstalled && !g_scenePending) {
            int scw = ScWatchRecheck();
            if (scw == 2 && !g_scFellBack) {
                g_scFellBack = true;
                g_sceneMode = false;
                ScWaitBusy(2000);                   // v8.8: içerideki kare bitsin (500→2000: takılan kareye daha çok süre)
                if (IMOD::g_app) IMOD::g_app->Floating = false;
                if (!BkGlobalReady()) CreateDevice();   // v8.4: backend'e gore
                for (auto* hh : g_hosts)
                    if (hh->hwnd && !IsWindowVisible(hh->hwnd) && hh->form->Visible)
                        ShowWindow(hh->hwnd, SW_SHOW);
                ScLog("[BEKCI] kanca 15 sn ateslemedi — formlar pencerelere tasindi");
                ScLog("           (ImguimDemo_debug.txt'yi inceleyin: cihaz yolu/aday — F9 ile tekrar denenebilir)");
            }
        }
)SPD";

// v8.8 — SAHNE'YE ÖZEL render-thread blokları (yalnız "Panel: SCENE" DLL'lerinde
// var): kancasız (Panel: VAR/YOK) DLL'lerde bu semboller HiÇ TANIMLI DEĞİLDİ —
// v8.6/v8.7'de SEH kurtarma bloğu koşulsuz eklendiği için SCENE OLMAYAN DLL
// derlemesi KIRIKTI (audit bulgusu; v8.8'de placeholder'a alındı).
static const char* kSceneStat = R"SST(
        // v8.6: DURUM KALP ATIŞI — ImguimDemo_status.txt (injector.exe BUNU izler)
        {
            static DWORD s_statT = 0;
            if (!s_statT || tNow - s_statT > 1000) { s_statT = tNow; ScStatusHeartbeat(); }
        }
)SST";
static const char* kSceneRescue = R"SCR(
        // v8.6: SEH KURTARMA — sahnede çöküş yakalandı (oyun YAŞIYOR):
        // formlar PENCERE moduna taşınır; NEDENİ ImguimDemo_crash.txt'te yazar
        if (InterlockedExchange(&g_scFallReq, 0) != 0 && g_sceneMode) {
            g_sceneMode = false;
            ScWaitBusy(2000);                      // v8.8: 500→2000 (takılan kareye süre)
            if (g_scBusy != 0)
                ScLog("[KURTARMA] oyun thread'i karede takildi — pencere modu yine de aciliyor");
            ScUnhook();                            // kanca inmiş olmalı; garantiyi al
            if (IMOD::g_app) IMOD::g_app->Floating = false;
            if (!BkGlobalReady()) CreateDevice();   // v8.4: backend'e göre
            for (auto* hh : g_hosts)
                if (hh->hwnd && !IsWindowVisible(hh->hwnd) && hh->form->Visible)
                    ShowWindow(hh->hwnd, SW_SHOW);
            ScLog("[KURTARMA] sahnede cokus YAKALANDI (SEH) — formlar PENCERE modunda, oyun yasiyor");
            ScLog("           cokusun NEDENI: ImguimDemo_crash.txt (DLL'IN yaninda) — gonderin!");
        }
)SCR";

// v7.9 — F9 gövdesi (SCENE OLMAYAN DLL'ler): VAR <-> YOK — birebir korunur
static const char* kF9V79 = R"F9V(            g_ownWin = !g_ownWin;
            if (g_ownWin) {
                // ---- Panel: VAR → YOK — formları KONAKTAN KOPAR -------------
                // (owned → bağımsız; görev çubuğu düğmesi geri gelir; pencere
                // oyun penceresinin DIŞINA taşınabilir artık)
                for (auto* hh : g_hosts) {
                    if (!hh->hwnd || !IsWindow(hh->hwnd)) continue;
                    SetWindowLongPtrW(hh->hwnd, GWLP_HWNDPARENT, 0);            // sahipsiz
                    LONG_PTR ex = GetWindowLongPtrW(hh->hwnd, GWL_EXSTYLE);
                    SetWindowLongPtrW(hh->hwnd, GWL_EXSTYLE, ex | WS_EX_APPWINDOW);  // görev çubuğu
                    LONG_PTR st = GetWindowLongPtrW(hh->hwnd, GWL_STYLE);
                    SetWindowLongPtrW(hh->hwnd, GWL_STYLE, st | WS_SYSMENU | WS_MINIMIZEBOX);
                    SetWindowPos(hh->hwnd, nullptr, 0, 0, 0, 0,
                                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
                }
                g_hostWnd = nullptr;                   // konak izlemeyi bırak
                g_hostOrigin.x = g_hostOrigin.y = -1;
            } else {
                // ---- Panel: YOK → VAR — konak aramasını HEMEN tetikle -------
                // (aşağıdaki izleme bloğu bulunca owned yapar + içine çeker;
                // 250 ms arama zamanlayıcısını sıfırla → anında dener)
                g_hostWnd = nullptr;
                g_hostOrigin.x = g_hostOrigin.y = -1;
                g_hostTryT = 0;
            })F9V";

static const char* kMainDll = R"MAINDLL(// dllmain.cpp — IMGUI_GOD_SSSTIER üretimi (DirectX 11 — "Proje: DLL" / ENJEKSİYON modu)
// ============================================================================
// v7.7 "Proje: DLL" (+ v7.8 panel): bu DLL bir işleme ENJEKTE edildiğinde
// (ya da bir program LoadLibrary ile yüklediğinde) formlar açılır:
//   * "Panel: YOK" — HER FORM kendi çerçevesiz penceresiyle masaüstünde:
//     KONAĞIN (oyunun) penceresinden BAĞIMSIZ; penceresinin DIŞINA da
//     sürüklenebilir. Her formun kendi takas zinciri + ImGui bağlamı →
//     ShowForm("Form2") YENİ pencere açar, boyutlar karışmaz.
//   * "Panel: VAR" (v7.8) — formlar KONAĞIN (ör. 64bit_game.exe) penceresinin
//     İÇİNDE açılır: EK panel penceresi YOKTUR (konak = oyunun penceresi).
//     Form penceresi oyun penceresinin DIŞINA ÇIKAMAZ: sürüklerken
//     kenarlarında DURUR (WM_MOVING/WM_SIZING kelepçesi), programatik
//     taşıma da kelepçelenir (WM_WINDOWPOSCHANGING), oyun penceresiyle
//     BİRLİKTE hareket eder ve oyunun ÜSTÜNDE kalır (owned pencere).
//   * INSERT tuşu: tüm formları gizle / geri aç. Tüm formlar kapalı olsa bile
//     iş parçacığı BEKLER — enjekte edilen işlem ASLA kapatılmaz
//     (ExitProcess ÇAĞRILMAZ).
//   * Panel: SCENE (v8.0): formlar OYUNUN SAHNESİNDE çizilir — lpd3d gibi:
//     grafik API tespiti (exe importu = kesin kanıt) + cihaz işaretçisi
//     exe-desen taramasıyla bulunur; EndScene vtable kancası kurulur ve
//     formlar oyunun KENDİ cihazında çizilir (D3D8/D3D9 — mt2hook v2.4
//     kırmızı kutu tekniğinin ImGui'li hali). F9: SAHNE ↔ DIŞARIDA geçiş.
//   * F9 tuşu (v7.9): Panel VAR ↔ YOK ÇALIŞMA ANINDA geçiş — "çifte özellik":
//     VAR'dayken bas → formlar KONAKTAN KOPAR (panel yok gibi bağımsız pencere,
//     oyun penceresinin DIŞINA taşınabilir); YOK'ken bas → konak bulunup
//     formlar YENİDEN konağa bağlanır + içine çekilir (kelepçe geri gelir).
//     Bu kod yalnız DLL şablonunda vardır → özellik SADECE DLL'lerde var.
//   * Dışa açılan işlevler (GetProcAddress ile):
//       imod_start()  → menüyü (yeniden) başlat
//       imod_stop()   → menüyü tamamen durdur (pencereler + cihaz temizlenir)
//       imod_toggle() → INSERT tuşuyla aynı iş
//       imod_mode()   → F9 tuşuyla aynı iş (v7.9): Panel VAR ↔ YOK geçişi
//   * Fontlar DLL'İN YANINDAKİ fonts/ klasöründe aranır (DLL ile birlikte
//     taşıyın — konağın çalışma klasörü önemsizdir).
//   * v8.4: DLL üretimi SEÇİLİ DX'i kullanır (dx8/dx9/dx10/dx11/dx12) —
//     "hep DX11" kısıtı kalktı. Backend'e özel kod DLL-BK bloğunda gelir
//     (dx8 = özel sabit-işlev çizer; d3d8.dll dinamik yüklenir).
//     SAHNE modu değişmez: oyunun motoru otomatik bulunur (D3D8/D3D9).
// ============================================================================
#include <windows.h>
static HINSTANCE g_hInstDll = nullptr;          // DllMain doldurur
#define IMOD_MODULE ((HMODULE)g_hInstDll)       // fontlar DLL'İN klasöründe aranır
#include "Global.h"
#include "__STARTFORM__.h"
#include "imgui/backends/imgui_impl_win32.h"
__DLLBKINC__

IMOD::App* IMOD::g_app = nullptr;   // Global.h extern tanımı (file scope)
extern LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

// ---- durum (iş parçacığı güvenli bayraklar) --------------------------------
static volatile LONG g_threadUp = 0;     // render iş parçacığı çalışıyor mu
static volatile LONG g_quit = 0;         // iş parçacığına çıkış sinyali
static volatile LONG g_toggleReq = 0;    // imod_toggle() isteği (thread'de uygulanır)
static volatile LONG g_modeReq = 0;      // v7.9: F9/imod_mode() isteği (thread'de uygulanır)
static volatile LONG g_dllMainDone = 0;  // DllMain bitti mi (loader-kilit güvenli başlangıç)

// ---- HER FORM KENDİ PENCERESİNDE ("Panel: YOK" mimarisi) --------------------
static const wchar_t* g_wcName = L"IMODDllForm";
struct FormHost {
    IMOD::FormBase* form = nullptr;
    HWND hwnd = nullptr;
    DWORD style = 0;
__DLLHOSTBK__
    ImGuiContext* ctx = nullptr;             // bu formun ImGui bağlamı
    UINT rw = 0, rh = 0;                     // bekleyen yeniden boyutlandırma
    int titleBarH = 29;                      // WM_NCHITTEST sürükleme şeridi
    bool dying = false;   // v7.7: pencere kapanıyor — WndProc ImGui'e dokunmaz
};
__DLLBK__
static std::vector<FormHost*> g_hosts;
static FormHost* HostByHwnd(HWND h) { for (auto* p : g_hosts) if (p->hwnd == h) return p; return nullptr; }
static FormHost* HostByForm(IMOD::FormBase* f) { for (auto* p : g_hosts) if (p->form == f) return p; return nullptr; }

static std::wstring HostUtf8ToWide(const char* s) {
    std::wstring o; if (!s) return o;
    while (*s) {
        unsigned char c = (unsigned char)*s++;
        unsigned cp = c; int extra = 0;
        if (c >= 0xF0) { cp = c & 0x07; extra = 3; }
        else if (c >= 0xE0) { cp = c & 0x0F; extra = 2; }
        else if (c >= 0xC0) { cp = c & 0x1F; extra = 1; }
        for (int i = 0; i < extra && *s; i++) { cp = (cp << 6) | ((unsigned char)*s++ & 0x3F); }
        if (cp < 0x10000) o += (wchar_t)cp;
        else { cp -= 0x10000; o += (wchar_t)(0xD800 + (cp >> 10)); o += (wchar_t)(0xDC00 + (cp & 0x3FF)); }
    }
    return o;
}

// ---- v7.8 "Panel: VAR" — formlar KONAĞIN (oyun) penceresi İÇİNDE -------------
// g_ownWin == false (Panel: VAR): her form penceresi KONAĞIN penceresine SAHİP
//   (owned) yapılır — konağın ÜSTÜNDE kalır, görev çubuğunda AYRI düğme AÇMAZ,
//   EK panel penceresi YOKTUR (konak = oyun penceresinin KENDİSİ).
//   Pencere KONAĞIN İSTEMCİ alanından DIŞARI ÇIKAMAZ:
//     * WM_MOVING/WM_SIZING   → kullanıcı sürüklerken kenarlarda DURUR
//     * WM_WINDOWPOSCHANGING  → programatik taşıma/boyutlandırma da kelepçelenir
//   Konak pencere oynarsa formlar ONUNLA BİRLİKTE hareket eder (her karede).
// g_ownWin == true (Panel: YOK): v7.7 davranışı — BAĞIMSIZ pencereler; konağın
//   penceresinin DIŞINA da sürüklenebilir.
static bool g_ownWin = __OWNWINDOW__;          // false = "Panel: VAR" (konak içinde)
static volatile bool g_sceneMode = __SCENESTART__;   // v8.6: volatile (iki thread okur/yazar) --      // v8.0: true = SAHNE modu (formlar oyunun sahnesinde)
static volatile LONG g_scenePending = 0;       // v8.0: sahne kurulumu bekliyor (cihaz doğacak)
static DWORD g_sceneT0 = 0;                    // v8.0: sahne deneme başlangıcı
static HWND  g_hostWnd = nullptr;              // KONAK (oyun) penceresi — Panel: VAR
static POINT g_hostOrigin = { -1, -1 };        // konak istemci kökeni (ekran koord.)
static DWORD g_hostTryT = 0;                   // konak arama zamanlayıcısı (250 ms)

struct FindHostCtx { DWORD pid; HWND best; LONG64 area; };
static BOOL CALLBACK FindHostEnum(HWND h, LPARAM lp) {
    // ENJEKTE EDİLDİĞİMİZ işlemin ANA penceresini bul (ör. 64bit_game.exe):
    // bizim PID + görünür + üst düzey + sahipli (owned) DEĞİL + EN BÜYÜK istemcili.
    FindHostCtx* c = (FindHostCtx*)lp;
    DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
    if (pid != c->pid) return TRUE;                                 // bizim işlem değil
    if (!IsWindowVisible(h)) return TRUE;                           // gizli pencere
    wchar_t cls[64] = {}; GetClassNameW(h, cls, 64);
    if (lstrcmpW(cls, g_wcName) == 0) return TRUE;                  // bizim form pencereleri
    if (GetWindowLongPtrW(h, GWLP_HWNDPARENT) != 0) return TRUE;    // sahipli pencere
    if (GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return TRUE;
    RECT rc; if (!GetClientRect(h, &rc)) return TRUE;
    LONG64 a = (LONG64)(rc.right - rc.left) * (LONG64)(rc.bottom - rc.top);
    if (a > c->area) { c->area = a; c->best = h; }                  // en büyük istemci = oyun
    return TRUE;
}
static HWND FindHostWnd() {
    FindHostCtx c; c.pid = GetCurrentProcessId(); c.best = nullptr; c.area = 0;
    EnumWindows(FindHostEnum, (LPARAM)&c);
    return c.best;
}
// konak İSTEMCİ alanının EKRAN koordinatındaki dikdörtgeni (sınır BUDUR)
static bool HostBoundsScreen(RECT* out) {
    if (!out || !g_hostWnd || !IsWindow(g_hostWnd)) return false;
    RECT rc; if (!GetClientRect(g_hostWnd, &rc)) return false;
    POINT tl = { rc.left, rc.top }, br = { rc.right, rc.bottom };
    ClientToScreen(g_hostWnd, &tl); ClientToScreen(g_hostWnd, &br);
    out->left = tl.x; out->top = tl.y; out->right = br.x; out->bottom = br.y;
    return true;
}
// v7.8: bu pencere "Panel: VAR" kelepçesinde mi? (konağa SAHİP yapılmışsa)
static bool FormClamped(HWND h) {
    return !g_ownWin && h && GetWindowLongPtrW(h, GWLP_HWNDPARENT) != 0;
}
__SCENEBLOCK__
// v7.8: konak penceresi ÖLDÜĞÜNDE form pencereleri de ölür (sahip cascade) —
// girdiyi temizle; form YAŞAR → HostEnsure yeni konakta pencereyi YENİDEN açar.
static void HostFree(FormHost* h) {
    h->dying = true;                       // WndProc artık ImGui'e dokunmaz
    BkHostCleanup(*h);                     // v8.4: takas zinciri/RTV/cihaz (backend'e göre)
    if (h->ctx) {
        ImGui::SetCurrentContext(h->ctx);
        BkImguiShutdown();                 // v8.4: ImGui backend kapatması
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext(h->ctx);
        h->ctx = nullptr;
    }
    h->hwnd = nullptr;
}

// çerçevesiz hit-test: ImGui başlık şeridi = taşıma (HTCAPTION), kenarlar =
// boyutlandırma, sağ-üst köşe (küçük X düğmesi) = istemci — tıklama ImGui'e gitsin
static LRESULT NcHitTest(HWND hWnd, LPARAM lParam) {
    FormHost* h = HostByHwnd(hWnd);
    int tbh = h ? h->titleBarH : 29;
    POINT pt = { (SHORT)LOWORD(lParam), (SHORT)HIWORD(lParam) };
    ScreenToClient(hWnd, &pt);
    RECT rc; GetClientRect(hWnd, &rc);
    if (pt.x < rc.left || pt.x >= rc.right || pt.y < rc.top || pt.y >= rc.bottom)
        return HTNOWHERE;
    if (pt.x >= rc.right - 36 && pt.x < rc.right - 4 && pt.y >= 3 && pt.y < tbh - 4)
        return HTCLIENT;                    // X (kapat) düğmesi alanı → ImGui
    const int E = 6, G = 20;                // kenar kalınlığı / sağ-alt tutamağı
    if (pt.x >= rc.right - G && pt.y >= rc.bottom - G) return HTBOTTOMRIGHT;
    bool l = pt.x < rc.left + E, r = pt.x >= rc.right - E;
    bool t = pt.y < rc.top + E,  b = pt.y >= rc.bottom - E;
    if (l || r || t || b) {
        if (t && l) return HTTOPLEFT;
        if (t && r) return HTTOPRIGHT;
        if (b && l) return HTBOTTOMLEFT;
        if (b && r) return HTBOTTOMRIGHT;
        if (t) return HTTOP;
        if (b) return HTBOTTOM;
        return l ? HTLEFT : HTRIGHT;
    }
    if (pt.y < tbh) return HTCAPTION;       // ImGui başlık şeridi → pencereyi TAŞI
    return HTCLIENT;
}
// form penceresi oluştur (form ilk kez görünür olduğunda)
static FormHost* HostEnsure(IMOD::FormBase* f) {
    FormHost* e = HostByForm(f);
    if (e) {
        if (e->hwnd && IsWindow(e->hwnd)) return e;
        HostFree(e);   // v7.8: penceresi ÖLMÜŞ (konak kapandı) → temizle, yeniden aç
    }
    if (!BkGlobalReady()) return nullptr;   // v8.4: backend globali (cihaz/fabrika) hazır mı
    FormHost* h = e ? e : new FormHost();   // girdiyi GERİ KULLAN (aynı form)
    h->form = f;
    h->dying = false;
    // v7.8: Panel: VAR → pencere KONAĞIN (oyun) penceresine SAHİP (owned) yapılır
    // ve KONAĞIN İSTEMCİ alanının İÇİNE konur — EK panel penceresi AÇILMAZ, görev
    // çubuğunda AYRI düğme ÇIKMAZ. Panel: YOK → v7.7: bağımsız üst düzey pencere.
    bool inHost = !g_ownWin && g_hostWnd && IsWindow(g_hostWnd);
    RECT hb = { 0, 0, 0, 0 };
    if (inHost && !HostBoundsScreen(&hb)) inHost = false;   // konak anında öldüyse serbest aç
    HWND owner = inHost ? g_hostWnd : nullptr;
    h->style = inHost ? WS_POPUP : (WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX);
    int w = f->DesignW > 0 ? f->DesignW : 430;
    int ht = f->DesignH > 0 ? f->DesignH : 460;
    RECT wr = { 0, 0, w, ht };
    AdjustWindowRect(&wr, h->style, FALSE);
    int ww = wr.right - wr.left, wh = wr.bottom - wr.top;
    int x, y;
    if (inHost) {
        int hw = hb.right - hb.left, hh = hb.bottom - hb.top;
        if (ww > hw) ww = hw;               // konağa sığdır (kelepçe de güvence)
        if (wh > hh) wh = hh;
        int idx = (int)g_hosts.size();
        x = hb.left + (hw - ww) / 2;  y = hb.top + (hh - wh) / 2;         // ilk: konak içinde ortala
        if (idx > 0) { x = hb.left + 30 + (idx % 12) * 36; y = hb.top + 30 + (idx % 12) * 36; }
    } else {
        int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
        int idx = (int)g_hosts.size();
        x = (sw - ww) / 2; y = (sh - wh) / 2;                            // ilk form: ortala
        if (idx > 0) { x = 60 + (idx % 12) * 36; y = 60 + (idx % 12) * 36; } // sonrakiler: basamaklı
    }
    if (x < 0) x = 0; if (y < 0) y = 0;
    const char* t8 = (f->Title && *f->Title) ? f->Title : f->Name;
    h->hwnd = CreateWindowExW(inHost ? 0 : WS_EX_APPWINDOW, g_wcName, HostUtf8ToWide(t8).c_str(), h->style,
                              x, y, ww, wh, owner, nullptr, g_hInstDll, nullptr);
    if (!h->hwnd) { if (!e) delete h; return nullptr; }
    // v8.4 — backend'e özel pencere kurulumu: takas zinciri / cihaz / RTV
    // (dx11/dx10: paylaşılan cihaz üstünde DXGI zinciri; dx9/dx8: pencere
    //  başına cihaz; dx12: zincir + komut altyapısı + RTV yığını)
    if (!BkHostCreate(*h, w, ht)) {
        if (h->hwnd) DestroyWindow(h->hwnd);
        h->hwnd = nullptr;
        if (!e) delete h;                   // yeniden kullanılan girdi listede KALIR
        return nullptr;                     // (bir sonraki karede tekrar denenir)
    }
    h->ctx = ImGui::CreateContext();
    ImGui::SetCurrentContext(h->ctx);
    IMOD::SetupFonts();                     // fonts/ — DLL'İN yanında (IMOD_MODULE)
    ImGuiIO& hio = ImGui::GetIO(); (void)hio;
    hio.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    hio.IniFilename = nullptr;              // imgui.ini YOK → TASARIM boyutu
    __THEMECALL__
    ImGui_ImplWin32_Init(h->hwnd);
    BkImguiInit(*h);                        // v8.4: ImGui_ImplDX*_Init (backend'e göre)
    if (!e) g_hosts.push_back(h);           // yeniden kullanılan girdi zaten listede
    ShowWindow(h->hwnd, SW_SHOW);
    UpdateWindow(h->hwnd);
    return h;
}LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    FormHost* hh = HostByHwnd(hWnd);
    // v7.7 KAPATMA ÇÖKÜŞÜ DÜZELTMESİ: pencere kapanırken (dying) ImGui
    // işleyicisine ASLA girme — bağlam yok edildikten sonra gelen mesajlar
    // SERBEST belleği okur (imgui_impl_win32.cpp:641 okuma ihlali bd=0x..F7).
    ImGuiContext* _prevCtx = nullptr;
    bool _skip = (hh && hh->dying);
    if (!_skip && hh && hh->ctx) { _prevCtx = ImGui::GetCurrentContext(); ImGui::SetCurrentContext(hh->ctx); }
    bool _handled = !_skip && ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam) != 0;
    if (_prevCtx) ImGui::SetCurrentContext(_prevCtx);
    if (_handled) return true;
    switch (msg) {
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED) return 0;
        if (hh) { hh->rw = LOWORD(lParam); hh->rh = HIWORD(lParam); }
        return 0;
    case WM_GETMINMAXINFO:                  // form penceresi aşırı küçülmesin
        if (hh) { MINMAXINFO* mmi = (MINMAXINFO*)lParam; mmi->ptMinTrackSize.x = 140; mmi->ptMinTrackSize.y = 100; return 0; }
        break;
    case WM_CLOSE:                          // formu kapatmak = O formu TAM kapatmak
        if (hh && hh->form) { hh->form->Close(); return 0; }
        break;
    case WM_NCHITTEST:                      // çerçevesiz sürükle/boyutlandır
        if (hh) return NcHitTest(hWnd, lParam);
        break;
    case WM_MOVING:                          // v7.8 Panel:VAR — sürükleme dikdörtgeni
    case WM_SIZING: {                        // KONAĞIN istemci alanına KELEPÇELENİR:
        if (FormClamped(hWnd)) {             // form oyun penceresinin DIŞINA çıkamaz
            RECT hb;
            if (HostBoundsScreen(&hb)) {
                RECT* r = (RECT*)lParam;
                int rw = r->right - r->left, rh = r->bottom - r->top;
                if (rw > hb.right - hb.left) rw = hb.right - hb.left;
                if (rh > hb.bottom - hb.top) rh = hb.bottom - hb.top;
                if (r->left < hb.left) { r->left = hb.left; r->right = hb.left + rw; }
                if (r->top  < hb.top)  { r->top  = hb.top;  r->bottom = hb.top + rh; }
                if (r->right  > hb.right)  { r->right  = hb.right;  r->left  = hb.right - rw; }
                if (r->bottom > hb.bottom) { r->bottom = hb.bottom; r->top   = hb.bottom - rh; }
                return TRUE;                 // dikdörtgeni BİZ değiştirdik
            }
        }
        break;
    }
    case WM_WINDOWPOSCHANGING: {             // v7.8: programatik taşıma da kelepçede
        if (FormClamped(hWnd)) {             // (SetWindowPos/SC_MOVE hepsi buradan geçer)
            RECT hb;
            if (HostBoundsScreen(&hb)) {
                WINDOWPOS* wp = (WINDOWPOS*)lParam;
                RECT cur; GetWindowRect(hWnd, &cur);
                int w   = (wp->flags & SWP_NOSIZE) ? (cur.right - cur.left)  : wp->cx;
                int hgt = (wp->flags & SWP_NOSIZE) ? (cur.bottom - cur.top)  : wp->cy;
                if (w   > hb.right - hb.left) w   = hb.right - hb.left;   // konağa sığdır
                if (hgt > hb.bottom - hb.top) hgt = hb.bottom - hb.top;
                int x = (wp->flags & SWP_NOMOVE) ? cur.left : wp->x;
                int y = (wp->flags & SWP_NOMOVE) ? cur.top  : wp->y;
                if (x < hb.left) x = hb.left;                     // kenarlarında DUR
                if (y < hb.top)  y = hb.top;
                if (x + w   > hb.right)  x = hb.right - w;
                if (y + hgt > hb.bottom) y = hb.bottom - hgt;
                if (!(wp->flags & SWP_NOMOVE)) { wp->x = x; wp->y = y; }
                if (!(wp->flags & SWP_NOSIZE)) { wp->cx = w; wp->cy = hgt; }
            }
        }
        break;
    }
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU) return 0;
        break;
    // NOT: WM_DESTROY'da PostQuitMessage YOK — DLL'de form penceresi kapanışı
    // İŞLEMİ/iş parçacığını bitirmez (INSERT ile menü geri açılır).
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

// form karesi — exe "Panel:YOK" ile aynı: pencere yoksa açılır, OnLoad/Timer
// doğru ImGui bağlamı aktifken çalışır, çizim + sunum bu pencereye yapılır.
static void HostFrameCB(IMOD::FormBase* f, float dt) {
    FormHost* h = HostEnsure(f);
    if (!h) return;
    ImGui::SetCurrentContext(h->ctx);
    if (h->rw != 0 || h->rh != 0) BkResize(*h);   // v8.4: boyutlandı → backend'e göre
    BkFrameBegin(*h);                             // v8.4: renderer NewFrame (dx12: kayıt kurulumu)
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    if (!f->Loaded) { f->OnLoad(); f->Loaded = true; }
    f->TickTimers(dt);
    f->Render();
    h->titleBarH = (int)(ImGui::GetStyle().FramePadding.y * 2.0f + ImGui::GetFontSize()) + 1;
    ImGui::Render();
    BkFrameRender(*h);                            // v8.4: temizle + çiz + sun (backend'e göre)
}

// ---- render iş parçacığı -----------------------------------------------------
static DWORD WINAPI RenderThread(LPVOID) {
    if (InterlockedCompareExchange(&g_threadUp, 1, 0) != 0) return 0;   // zaten açık
    g_quit = 0;
    // DllMain'in loader kilidini BIRAKMASINI bekle: iş parçacığı DllMain içinde
    // başlatılıyor; D3D11 kurulumu kilit TUTULURKEN yapılırsa ölümcül kilit
    //lenebilir (200 ms güvenli üst sınır).
    for (int i = 0; i < 20 && !g_dllMainDone && !g_quit; i++) Sleep(10);
    if (g_quit) { InterlockedExchange(&g_threadUp, 0); return 0; }
    WNDCLASSEXW wc = { sizeof(wc), CS_CLASSDC, WndProc, 0L, 0L, g_hInstDll, nullptr, nullptr, nullptr, nullptr, g_wcName, nullptr };
    RegisterClassExW(&wc);
    if (g_sceneMode) {
        // v8.0 "Panel: SCENE": DX11 cihazı ERTENİR — formlar oyunun cihazında
        // çizilecek (EndScene kancası). Kurulum döngüde 500 ms'de bir denenir
//        kurulum döngüde 500 ms'de bir denenir; 20 sn içinde cihaz
//        doğmazsa pencere moduna dönülür.
        g_scenePending = 1;
        g_sceneT0 = GetTickCount();
    } else if (!CreateDevice()) { UnregisterClassW(g_wcName, g_hInstDll); InterlockedExchange(&g_threadUp, 0); return 0; }

    IMOD::App app;
    IMOD::g_app = &app;
    app.HostFrame = HostFrameCB;             // HER FORM kendi penceresinde çizilir
    __STARTFORM__ __STARTVAR__;                   // açılış formu (editörde işaretlenen)
    __STARTVAR__.Name = "__STARTFORM__";         // GotoForm/ShowForm ada göre bulur
    __STARTVAR__.DesignW = __STARTW__;            // tasarım boyutu = pencere boyutu
    __STARTVAR__.DesignH = __STARTH__;
    __STARTVAR__.Title = u8"__STARTTITLE__";      // görev çubuğu + ImGui başlığı
    app.Register(&__STARTVAR__);
    __STARTVAR__.Show();

    DWORD tPrev = GetTickCount();
    bool insPrev = false;
    bool f9Prev   = false;   // v7.9: F9 kenar tetikleme (Panel VAR/YOK geçişi)
    while (!g_quit) {
        MSG msg;
        while (PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg); DispatchMessage(&msg);
        }
        DWORD tNow = GetTickCount();
        float dt = (tNow - tPrev) / 1000.0f; if (dt > 0.25f) dt = 0.25f;
        tPrev = tNow;
        // v8.6: DURUM KALP ATIŞI — ImguimDemo_status.txt (injector.exe BUNU izler)
        // (v8.8: SCENE'e özgü — kancasız DLL'de kalp atışı YOK, placeholder ile gelir)
__SCENESTAT__
        // INSERT tuşu → menüyü aç/kapa (imod_toggle() isteği de burada uygulanır)
        bool ins = (GetAsyncKeyState(VK_INSERT) & 0x8000) != 0;
        bool wantToggle = (ins && !insPrev) || InterlockedExchange(&g_toggleReq, 0) != 0;
        insPrev = ins;
        if (wantToggle) {
            if (app.AnyVisible()) { for (auto* f : app.Forms) f->Hide(); }
            else __STARTVAR__.Show();       // menüyü geri aç (açılış formu)
        }
        // v7.9 — F9: Panel VAR/YOK ÇALIŞMA ANINDA geçiş (imod_mode() isteği de
        // burada uygulanır). INSERT menüyü GİZLER; F9 pencere MİMARİSİNİ değiştirir.
        // Formlar kapalıyken de çalışır (aşağıdaki AnyVisible çıkışı ÖNCESİNE konur).
        bool f9 = (GetAsyncKeyState(VK_F9) & 0x8000) != 0;
        bool wantMode = (f9 && !f9Prev) || InterlockedExchange(&g_modeReq, 0) != 0;
        f9Prev = f9;
        if (wantMode) {
__F9BODY__
        }
__SCENEPEND__
__SCENERESCUE__

        if (!app.AnyVisible()) {
            // tüm formlar kapalı → pencereleri gizle ve INSERT'i bekle;
            // İŞLEM YAŞAR (DLL konağı ASLA kapatılmaz)
            for (auto* hh : g_hosts) if (IsWindowVisible(hh->hwnd)) ShowWindow(hh->hwnd, SW_HIDE);
            Sleep(15);
            continue;
        }
        // ---- v7.8 Panel: VAR — KONAK (oyun) penceresi izleme -------------------
        // Konak bulunamadıysa ARA (250 ms'de bir); bulununca var olan serbest
        // formları KONAĞA bağla + içine çek (kullanıcı menüyü kaybetmez). Konak
        // TAŞINDIYSA formlar onunla BİRLİKTE hareket eder; istemcisi KÜÇÜLDÜYSE
        // formlar içine sığdırılır (küçültülür).
        if (!g_ownWin) {
            RECT hb2;
            DWORD nowT = GetTickCount();
            if (g_hostWnd && !IsWindow(g_hostWnd)) {      // konak ÖLDÜ (kapanma/tam ekran)
                g_hostWnd = nullptr;
                g_hostOrigin.x = g_hostOrigin.y = -1;
            }
            if (!g_hostWnd && nowT - g_hostTryT > 250) {
                g_hostTryT = nowT;
                g_hostWnd = FindHostWnd();
                if (g_hostWnd) {                          // bulundu → formları bağla
                    for (auto* hh : g_hosts) {
                        if (!hh->hwnd || !IsWindow(hh->hwnd)) continue;
                        SetWindowLongPtrW(hh->hwnd, GWLP_HWNDPARENT, (LONG_PTR)g_hostWnd);
                        LONG_PTR ex2 = GetWindowLongPtrW(hh->hwnd, GWL_EXSTYLE);
                        if (ex2 & WS_EX_APPWINDOW)          // v7.9: owned pencere görev
                            SetWindowLongPtrW(hh->hwnd, GWL_EXSTYLE, ex2 & ~WS_EX_APPWINDOW);   // çubuğuna DÜŞMEZ
                        LONG_PTR hex = GetWindowLongPtrW(g_hostWnd, GWL_EXSTYLE);
                        if (hex & WS_EX_TOPMOST)          // konak her zaman üstteyse form de
                            SetWindowPos(hh->hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                    }
                }
            }
            if (g_hostWnd && HostBoundsScreen(&hb2)) {
                if (g_hostOrigin.x >= 0) {                // konak TAŞINDI → formlar da
                    int dx = hb2.left - g_hostOrigin.x, dy = hb2.top - g_hostOrigin.y;
                    if (dx || dy)
                        for (auto* hh : g_hosts) {
                            if (!hh->hwnd || !IsWindow(hh->hwnd)) continue;
                            RECT rc; GetWindowRect(hh->hwnd, &rc);
                            SetWindowPos(hh->hwnd, nullptr, rc.left + dx, rc.top + dy, 0, 0,
                                         SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                        }
                }
                g_hostOrigin.x = hb2.left; g_hostOrigin.y = hb2.top;
                for (auto* hh : g_hosts) {                // sığdır (konak küçüldüyse)
                    if (!hh->hwnd || !IsWindow(hh->hwnd)) continue;
                    RECT rc; GetWindowRect(hh->hwnd, &rc);
                    int fw2 = rc.right - rc.left, fh2 = rc.bottom - rc.top;
                    int nx = rc.left, ny = rc.top, nw = fw2, nh = fh2;
                    if (nw > hb2.right - hb2.left) nw = hb2.right - hb2.left;
                    if (nh > hb2.bottom - hb2.top) nh = hb2.bottom - hb2.top;
                    if (nx < hb2.left) nx = hb2.left;
                    if (ny < hb2.top) ny = hb2.top;
                    if (nx + nw > hb2.right) nx = hb2.right - nw;
                    if (ny + nh > hb2.bottom) ny = hb2.bottom - nh;
                    if (nx != rc.left || ny != rc.top || nw != fw2 || nh != fh2)
                        SetWindowPos(hh->hwnd, nullptr, nx, ny, nw, nh,
                                     SWP_NOZORDER | SWP_NOACTIVATE);
                }
            }
        }
        if (!g_sceneMode) app.Frame(dt);   // v8.0: sahne modundayken kancadaki ScFrame çizer
        else Sleep(4);   // v8.6: sahne modunda bu thread boşta — CPU yakmasın (v8.5 meşgul döngüsüydü)
        // pencere ↔ form görünürlüğü eşit tut: gizlenen formun penceresi gizlenir
        // (HideForm/GotoForm/CloseForm + X düğmesi), YENİDEN açılan formunki geri
        // GÖSTERİLİR (INSERT ile menü geri dönünce pencere de geri gelsin!)
        // v7.8: KONAK kapanırsa form pencereleri de ölür (sahip cascade) — ölü
        // girdiler temizlenir; formlar YAŞAR, HostEnsure yeni konakta YENİDEN açar.
        for (size_t hi = 0; hi < g_hosts.size(); ) {
            FormHost* hh = g_hosts[hi];
            if (hh->hwnd && !IsWindow(hh->hwnd)) {     // pencere öldü → girdiyi kaldır
                HostFree(hh);
                g_hosts.erase(g_hosts.begin() + hi);
                continue;                              // görünür form → HostEnsure yeniden açar
            }
            if (!g_sceneMode && hh->form->Visible && hh->hwnd && !IsWindowVisible(hh->hwnd)) ShowWindow(hh->hwnd, SW_SHOW);   // v8.0: sahnede OS penceresi AÇILMAZ
            if (!hh->form->Visible && hh->hwnd && IsWindowVisible(hh->hwnd)) ShowWindow(hh->hwnd, SW_HIDE);
            hi++;
        }
    }
    __SCENESHUT__
    // TEMİZLİK (v7.7 sırası — kapatma çöküşü düzeltmesi): ÖNCE pencereler,
    // SONRA gfx nesneleri, EN SON ImGui bağlamları.
    for (auto* hh : g_hosts) hh->dying = true;          // WndProc: ImGui'e dokunma
    for (auto* hh : g_hosts) {
        if (hh->hwnd) { DestroyWindow(hh->hwnd); hh->hwnd = nullptr; }   // 1) PENCERE
        BkHostCleanup(*hh);                                               // 2) GFX NESNELERİ (v8.4)
        ImGui::SetCurrentContext(hh->ctx);                                // 3) IMGUI BAĞLAMI
        BkImguiShutdown();                                                // v8.4
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext(hh->ctx);
        delete hh;
    }
    g_hosts.clear();
    IMOD::g_app = nullptr;
    UnregisterClassW(g_wcName, g_hInstDll);
    BkGlobalCleanup();                                                    // 4) GLOBAL cihaz/fabrika (v8.4)
    InterlockedExchange(&g_threadUp, 0);
    return 0;
}

// ---- dışa açılan API (LoadLibrary + GetProcAddress ile) ----------------------
extern "C" __declspec(dllexport) BOOL WINAPI imod_start() {
    if (g_threadUp) return TRUE;                     // zaten çalışıyor
    HANDLE t = CreateThread(nullptr, 0, RenderThread, nullptr, 0, nullptr);
    if (!t) return FALSE;
    CloseHandle(t);
    return TRUE;
}
extern "C" __declspec(dllexport) void WINAPI imod_stop() { InterlockedExchange(&g_quit, 1); }
extern "C" __declspec(dllexport) void WINAPI imod_toggle() {
    if (!g_threadUp) { imod_start(); return; }       // kapalıysa başlat
    InterlockedExchange(&g_toggleReq, 1);            // açıksa thread içinde tersle
}
extern "C" __declspec(dllexport) void WINAPI imod_mode() {
    // v7.9: Panel VAR ↔ YOK çalışma anında geçiş — F9 tuşuyla AYNI iş
    if (!g_threadUp) { imod_start(); return; }       // kapalıysa başlat (mod = başlangıç)
    InterlockedExchange(&g_modeReq, 1);              // açıksa thread içinde tersle
}

// ---- DLL giriş noktası --------------------------------------------------------
BOOL WINAPI DllMain(HINSTANCE hInst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_hInstDll = hInst;
        DisableThreadLibraryCalls(hInst);
__SCENEFOREN__
        // ENJEKSİYON: DLL yüklenir yüklenmez menü açılır. Ağır iş (D3D11, ImGui)
        // iş parçacığında — g_dllMainDone işareti DllMain çıkışında konur.
        imod_start();
        InterlockedExchange(&g_dllMainDone, 1);
    } else if (reason == DLL_PROCESS_DETACH) {
        InterlockedExchange(&g_quit, 1);   // iş parçacığı temiz çıksın
__SCENEFORENOFF__
    }
    return TRUE;
}
)MAINDLL";


static std::string LowerFirst(std::string s) {
    if (!s.empty()) s[0] = (char)tolower((unsigned char)s[0]);
    return s;
}

// ===========================================================================
// v8.4 — DLL ÜRETİMİ BACKEND BAŞLI (dx8/dx9/dx10/dx11/dx12)
// "DLL üretimi hep DirectX 11 kullanır" kısıtı KALKTI: artık seçili motor,
// DLL'nin KENDİ pencerelerini (Panel: YOK / F9 dışarı modu) çizer:
//   dx11 : paylaşımlı cihaz + pencere başına IDXGISwapChain (v7.7 mimarisi)
//   dx10 : aynı DXGI düzeni — ID3D10Device + imgui_impl_dx10
//   dx9  : pencere başına IDirect3DDevice9 + imgui_impl_dx9
//   dx12 : paylaşımlı cihaz/kuyruk/SRV yığını + pencere başına takas zinciri,
//          komut ayırıcı/listesi/çiti — imgui_impl_dx12 (InitInfo API'si)
//   dx8  : ImGui DX8 backend'i YOK → dllmain içine gömülü ÖZEL sabit-işlev
//          çizer (mt2hook v2.4 + sahne bloğu slot tablosunun birebir aktarımı;
//          d3d8.h modern Windows SDK'da bulunmadığından d3d8.dll DİNAMİK
//          yüklenir, vtable ABI çağrıları yapılır — import kütüphanesi YOK)
// SAHNE modu (Panel: SCENE) değişmez: kancalar oyunun motorunu OTOMATİK
// bulur (D3D8/D3D9) — her varyantta Metin2'de oyunun KENDİ cihazında çizer.
// ===========================================================================
static std::string SdkRootNow();               // (aşağıda tanımlı — ileri bildiriş)
// üretimde ETKİLİ motor: "Proje: DLL" değilse DX8 → DX11'e düşer (EXE şablonu yok)
static int ProdBackend() {
    if (!forms::ProjectDll() && g_settings.backend == (int)EditorBackend::DX8)
        return (int)EditorBackend::DX11;
    return g_settings.backend;
}
// DLL'de bağlanacak kütüphaneler (dx8: HİÇBİRİ — dinamik yükleme)
static std::string DllBackendLibsVcx() {
    switch ((EditorBackend)ProdBackend()) {
    case EditorBackend::DX8:  return "";
    case EditorBackend::DX9:  return "d3d9.lib";
    case EditorBackend::DX10: return "d3d10.lib;d3dcompiler.lib";
    case EditorBackend::DX12: return "d3d12.lib;dxgi.lib;d3dcompiler.lib";
    case EditorBackend::DX11: return "d3d11.lib;dxgi.lib;d3dcompiler.lib";
    case EditorBackend::OPENGL3: return "opengl32.lib";
    }
    return "d3d11.lib;dxgi.lib";
}
// DLL üretiminin derleyeceği backend cpp'si (dx8 → boş: özel çizer dllmain'de)
static std::string DllBackendImpl() {
    switch ((EditorBackend)ProdBackend()) {
    case EditorBackend::DX9:  return "imgui_impl_dx9.cpp";
    case EditorBackend::DX10: return "imgui_impl_dx10.cpp";
    case EditorBackend::DX11: return "imgui_impl_dx11.cpp";
    case EditorBackend::DX12: return "imgui_impl_dx12.cpp";
    case EditorBackend::OPENGL3: return "imgui_impl_opengl3.cpp";
    case EditorBackend::DX8:  return "";
    }
    return "imgui_impl_dx11.cpp";
}

// ---------------------------------------------------------------------------
//  v8.4 — DLL backend blokları: her motor için __DLLBKINC__/__DLLHOSTBK__/__DLLBK__
//  yer tutucularını dolduran üç parça (include'lar / FormHost alanları / Bk* işlevleri).
//  Sabit arayüz (şablon iskeleti bunları çağırır):
//    CreateDevice()              — global kurulum (iş parçacığı başında, sahne modunda ATLANIR)
//    BkGlobalReady()             — global hazır mı (HostEnsure guard)
//    BkHostCreate(h,w,ht)        — pencere başına cihaz/zincir/RTV (false → pencere kapatılır)
//    BkHostCleanup(h)            — pencere başına gfx nesnesi temizliği
//    BkImguiInit(h)/Shutdown()   — ImGui_ImplDX*_Init/Shutdown
//    BkResize(h)                 — bekleyen boyutlandırma (h->rw/rh sıfırlanır)
//    BkFrameBegin(h)             — renderer NewFrame (+dx12: komut kaydı kurulumu)
//    BkFrameRender(h)            — temizle + ImGui çiz + Present
//    BkGlobalCleanup()           — iş parçacığı sonu: global serbest bırakma
// ---------------------------------------------------------------------------
struct DllBk { const char* inc; const char* host; const char* code; };

// ---- DX11 (v7.7 mimarisinin aynısı — referans uygulama) --------------------
static const char* kDllBkInc11 = R"DLLBK11(
#include "imgui/backends/imgui_impl_dx11.h"
#include <d3d11.h>
#include <dxgi.h>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
)DLLBK11";
static const char* kDllBkHost11 = R"DLLH11(
    IDXGISwapChain* swap = nullptr;          // bu pencerenin takas zinciri
    ID3D11RenderTargetView* rtv = nullptr;
)DLLH11";
static const char* kDllBkCode11 = R"DLLC11(
// ---- v8.4 DX11: paylaşılan cihaz + pencere başına DXGI takas zinciri --------
static ID3D11Device* g_dev = nullptr;
static ID3D11DeviceContext* g_ctx = nullptr;
static bool CreateDevice() {
    D3D_FEATURE_LEVEL fl;
    const D3D_FEATURE_LEVEL fls[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, fls, 2,
                                   D3D11_SDK_VERSION, &g_dev, &fl, &g_ctx);
    if (hr != S_OK)   // yazılım çizimi yedeği (ekran kartı yoksa / uzak masaüstü)
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, fls, 2,
                               D3D11_SDK_VERSION, &g_dev, &fl, &g_ctx);
    return hr == S_OK;
}
static bool BkGlobalReady() { return g_dev && g_ctx; }
static bool BkHostCreate(FormHost& h, int w, int ht) {
    (void)w; (void)ht;                       // zincir boyutu pencereden alınır
    DXGI_SWAP_CHAIN_DESC scd = {};
    scd.BufferCount = 2;
    scd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.OutputWindow = h.hwnd;
    scd.SampleDesc.Count = 1;
    scd.Windowed = TRUE;
    scd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    IDXGIDevice* dxgiDev = nullptr; IDXGIAdapter* ad = nullptr; IDXGIFactory* fac = nullptr;
    bool ok = false;
    if (SUCCEEDED(g_dev->QueryInterface(IID_PPV_ARGS(&dxgiDev))) &&
        SUCCEEDED(dxgiDev->GetAdapter(&ad)) &&
        SUCCEEDED(ad->GetParent(IID_PPV_ARGS(&fac))))
        ok = SUCCEEDED(fac->CreateSwapChain(g_dev, &scd, &h.swap));
    if (dxgiDev) dxgiDev->Release();
    if (ad) ad->Release();
    if (fac) fac->Release();
    return ok && h.swap;
}
static void BkHostCleanup(FormHost& h) {
    if (h.rtv) { h.rtv->Release(); h.rtv = nullptr; }
    if (h.swap) { h.swap->Release(); h.swap = nullptr; }
}
static void BkImguiInit(FormHost&) { ImGui_ImplDX11_Init(g_dev, g_ctx); }
static void BkImguiShutdown() { ImGui_ImplDX11_Shutdown(); }
static void BkResize(FormHost& h) {
    ImGui_ImplDX11_InvalidateDeviceObjects();
    if (h.rtv) { h.rtv->Release(); h.rtv = nullptr; }
    if (h.swap) h.swap->ResizeBuffers(0, h.rw, h.rh, DXGI_FORMAT_UNKNOWN, 0);
    h.rw = h.rh = 0;
    if (h.swap) {
        ID3D11Texture2D* back = nullptr;
        h.swap->GetBuffer(0, IID_PPV_ARGS(&back));
        if (back) { g_dev->CreateRenderTargetView(back, nullptr, &h.rtv); back->Release(); }
    }
}
static void BkFrameBegin(FormHost&) { ImGui_ImplDX11_NewFrame(); }
static void BkFrameRender(FormHost& h) {
    if (!h.rtv) return;
    const float clear[] = { 0.08f, 0.09f, 0.12f, 1.00f };
    g_ctx->OMSetRenderTargets(1, &h.rtv, nullptr);
    g_ctx->ClearRenderTargetView(h.rtv, clear);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    if (h.swap) h.swap->Present(1, 0);
}
static void BkGlobalCleanup() {
    if (g_ctx) { g_ctx->Release(); g_ctx = nullptr; }
    if (g_dev) { g_dev->Release(); g_dev = nullptr; }
}
)DLLC11";

// ---- DX10 (DXGI düzeni DX11 ile aynı; cihaz = ID3D10Device) ----------------
static const char* kDllBkInc10 = R"DLLBK10(
#include "imgui/backends/imgui_impl_dx10.h"
#include <d3d10.h>
#include <dxgi.h>
#pragma comment(lib, "d3d10.lib")
#pragma comment(lib, "dxgi.lib")
)DLLBK10";
static const char* kDllBkHost10 = R"DLLH10(
    IDXGISwapChain* swap = nullptr;
    ID3D10RenderTargetView* rtv = nullptr;
)DLLH10";
static const char* kDllBkCode10 = R"DLLC10(
// ---- v8.4 DX10: paylaşılan cihaz + pencere başına DXGI takas zinciri --------
static ID3D10Device* g_dev = nullptr;
static bool CreateDevice() {
    HRESULT hr = D3D10CreateDevice(nullptr, D3D10_DRIVER_TYPE_HARDWARE, nullptr,
                                   0, D3D10_SDK_VERSION, &g_dev);
    if (hr != S_OK)   // WARP yedeği (yazılım çizimi)
        hr = D3D10CreateDevice(nullptr, D3D10_DRIVER_TYPE_WARP, nullptr,
                               0, D3D10_SDK_VERSION, &g_dev);
    return hr == S_OK;
}
static bool BkGlobalReady() { return g_dev != nullptr; }
static bool BkHostCreate(FormHost& h, int w, int ht) {
    (void)w; (void)ht;
    DXGI_SWAP_CHAIN_DESC scd = {};
    scd.BufferCount = 2;
    scd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.OutputWindow = h.hwnd;
    scd.SampleDesc.Count = 1;
    scd.Windowed = TRUE;
    scd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    IDXGIDevice* dxgiDev = nullptr; IDXGIAdapter* ad = nullptr; IDXGIFactory* fac = nullptr;
    bool ok = false;
    if (SUCCEEDED(g_dev->QueryInterface(IID_PPV_ARGS(&dxgiDev))) &&
        SUCCEEDED(dxgiDev->GetAdapter(&ad)) &&
        SUCCEEDED(ad->GetParent(IID_PPV_ARGS(&fac))))
        ok = SUCCEEDED(fac->CreateSwapChain(g_dev, &scd, &h.swap));
    if (dxgiDev) dxgiDev->Release();
    if (ad) ad->Release();
    if (fac) fac->Release();
    return ok && h.swap;
}
static void BkHostCleanup(FormHost& h) {
    if (h.rtv) { h.rtv->Release(); h.rtv = nullptr; }
    if (h.swap) { h.swap->Release(); h.swap = nullptr; }
}
static void BkImguiInit(FormHost&) { ImGui_ImplDX10_Init(g_dev); }
static void BkImguiShutdown() { ImGui_ImplDX10_Shutdown(); }
static void BkResize(FormHost& h) {
    ImGui_ImplDX10_InvalidateDeviceObjects();
    if (h.rtv) { h.rtv->Release(); h.rtv = nullptr; }
    if (h.swap) h.swap->ResizeBuffers(0, h.rw, h.rh, DXGI_FORMAT_UNKNOWN, 0);
    h.rw = h.rh = 0;
    if (h.swap) {
        ID3D10Texture2D* back = nullptr;
        h.swap->GetBuffer(0, IID_PPV_ARGS(&back));
        if (back) { g_dev->CreateRenderTargetView(back, nullptr, &h.rtv); back->Release(); }
    }
}
static void BkFrameBegin(FormHost&) { ImGui_ImplDX10_NewFrame(); }
static void BkFrameRender(FormHost& h) {
    if (!h.rtv) return;
    const float clear[] = { 0.08f, 0.09f, 0.12f, 1.00f };
    g_dev->OMSetRenderTargets(1, &h.rtv, nullptr);
    g_dev->ClearRenderTargetView(h.rtv, clear);
    ImGui_ImplDX10_RenderDrawData(ImGui::GetDrawData());
    if (h.swap) h.swap->Present(1, 0);
}
static void BkGlobalCleanup() {
    if (g_dev) { g_dev->Release(); g_dev = nullptr; }
}
)DLLC10";

// ---- DX9 (pencere başına IDirect3DDevice9) ----------------------------------
static const char* kDllBkInc9 = R"DLLBK9(
#include "imgui/backends/imgui_impl_dx9.h"
#include <d3d9.h>
#pragma comment(lib, "d3d9.lib")
)DLLBK9";
static const char* kDllBkHost9 = R"DLLH9(
    IDirect3DDevice9* dev = nullptr;          // bu pencerenin D3D9 cihazı
)DLLH9";
static const char* kDllBkCode9 = R"DLLC9(
// ---- v8.4 DX9: paylaşılan IDirect3D9 fabrikası + pencere başına cihaz -------
static IDirect3D9* g_d3d9 = nullptr;
static bool CreateDevice() {
    if (!g_d3d9) g_d3d9 = Direct3DCreate9(D3D_SDK_VERSION);
    return g_d3d9 != nullptr;
}
static bool BkGlobalReady() { return g_d3d9 != nullptr; }
static void D9Params(D3DPRESENT_PARAMETERS& pp, HWND wnd, UINT w, UINT h) {
    pp = D3DPRESENT_PARAMETERS();
    pp.BackBufferWidth = w;
    pp.BackBufferHeight = h;
    pp.BackBufferFormat = D3DFMT_UNKNOWN;     // masaüstü biçimi (pencere modu)
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.hDeviceWindow = wnd;
    pp.Windowed = TRUE;
}
static bool BkHostCreate(FormHost& h, int w, int ht) {
    D3DPRESENT_PARAMETERS pp;
    D9Params(pp, h.hwnd, (UINT)w, (UINT)ht);
    static const D3DDEVTYPE types[3] = { D3DDEVTYPE_HAL, D3DDEVTYPE_REF, D3DDEVTYPE_SW };
    for (int t = 0; t < 3; t++)
        if (SUCCEEDED(g_d3d9->CreateDevice(D3DADAPTER_DEFAULT, types[t], h.hwnd,
                                           D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp, &h.dev)))
            return true;
    return false;
}
static void BkHostCleanup(FormHost& h) { if (h.dev) { h.dev->Release(); h.dev = nullptr; } }
static void BkImguiInit(FormHost& h) { ImGui_ImplDX9_Init(h.dev); }
static void BkImguiShutdown() { ImGui_ImplDX9_Shutdown(); }
static void BkResize(FormHost& h) {
    if (!h.dev) { h.rw = h.rh = 0; return; }
    D3DPRESENT_PARAMETERS pp;
    RECT rc; GetClientRect(h.hwnd, &rc);
    D9Params(pp, h.hwnd, (UINT)(rc.right - rc.left), (UINT)(rc.bottom - rc.top));
    ImGui_ImplDX9_InvalidateDeviceObjects();
    h.dev->Reset(&pp);
    ImGui_ImplDX9_CreateDeviceObjects();
    h.rw = h.rh = 0;
}
static void BkFrameBegin(FormHost&) { ImGui_ImplDX9_NewFrame(); }
static void BkFrameRender(FormHost& h) {
    if (!h.dev) return;
    h.dev->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(20, 23, 31), 1.0f, 0);
    if (SUCCEEDED(h.dev->BeginScene())) {
        ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
        h.dev->EndScene();
    }
    h.dev->Present(nullptr, nullptr, nullptr, nullptr);
}
static void BkGlobalCleanup() { if (g_d3d9) { g_d3d9->Release(); g_d3d9 = nullptr; } }
)DLLC9";

// ---- DX12 (paylaşılan cihaz/kuyruk/SRV yığını + pencere başına takas zinciri) --
static const char* kDllBkInc12 = R"DLLBK12(
#include "imgui/backends/imgui_impl_dx12.h"
#include <d3d12.h>
#include <dxgi.h>
#include <dxgi1_4.h>   // IDXGIFactory4 (WARP arayüzü için)
#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")
)DLLBK12";
static const char* kDllBkHost12 = R"DLLH12(
    IDXGISwapChain3* swap = nullptr;         // bu pencerenin takas zinciri (flip model;
                                             // GetCurrentBackBufferIndex IDXGISwapChain3'te)
    ID3D12Resource* bb[2] = { nullptr, nullptr };   // arka tamponlar
    ID3D12DescriptorHeap* rtvHeap = nullptr; // pencere başına RTV yığını (2 yuva)
    D3D12_CPU_DESCRIPTOR_HANDLE rtv[2] = {};
    ID3D12CommandAllocator* alloc[2] = { nullptr, nullptr };
    ID3D12GraphicsCommandList* cmd = nullptr;
    ID3D12Fence* fence = nullptr;
    HANDLE fenceEv = nullptr;
    unsigned long long fenceVal = 0;
)DLLH12";
static const char* kDllBkCode12 = R"DLLC12(
// ---- v8.4 DX12: paylaşılan cihaz+kuyruk+SRV yığını; pencere başına zincir ----
// (ImGui_ImplDX12_Init her FORM BAĞLAMINDA çağrılır — backend durumu bağlama
//  bağlıdır; cihaz/kuyruk/yığın nesneleri paylaşımlı, ayırıcı/liste/çit pencereye özeldir)
static ID3D12Device* g_dev = nullptr;
static ID3D12CommandQueue* g_queue = nullptr;
static ID3D12DescriptorHeap* g_srvHeap = nullptr;
static UINT g_srvInc = 0, g_srvNext = 0;
static void BkSrvAlloc(ImGui_ImplDX12_InitInfo*, D3D12_CPU_DESCRIPTOR_HANDLE* cpu,
                       D3D12_GPU_DESCRIPTOR_HANDLE* gpu) {
    cpu->ptr = g_srvHeap->GetCPUDescriptorHandleForHeapStart().ptr + (SIZE_T)g_srvNext * g_srvInc;
    gpu->ptr = g_srvHeap->GetGPUDescriptorHandleForHeapStart().ptr + (SIZE_T)g_srvNext * g_srvInc;
    g_srvNext++;
}
static void BkSrvFree(ImGui_ImplDX12_InitInfo*, D3D12_CPU_DESCRIPTOR_HANDLE, D3D12_GPU_DESCRIPTOR_HANDLE) {}
static bool CreateDevice() {
    if (g_dev) return true;
    HRESULT hr = D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&g_dev));
    if (FAILED(hr)) {                       // WARP yedeği (yazılım çizimi)
        IDXGIFactory4* fac = nullptr;
        if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&fac)))) {
            IDXGIAdapter1* warp = nullptr;
            if (SUCCEEDED(fac->EnumWarpAdapter(IID_PPV_ARGS(&warp)))) {
                D3D12CreateDevice(warp, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&g_dev));
                warp->Release();
            }
            fac->Release();
        }
    }
    if (!g_dev) return false;
    D3D12_COMMAND_QUEUE_DESC qd = {};
    qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    if (FAILED(g_dev->CreateCommandQueue(&qd, IID_PPV_ARGS(&g_queue)))) return false;
    D3D12_DESCRIPTOR_HEAP_DESC hd = {};
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;   // font dokusu SRV'leri (şader görünür)
    hd.NumDescriptors = 64;
    hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(g_dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&g_srvHeap)))) return false;
    g_srvInc = g_dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    return true;
}
static bool BkGlobalReady() { return g_dev && g_queue && g_srvHeap; }
static void BkRtvCreate(FormHost& h) {
    if (!h.swap || !h.rtvHeap) return;
    D3D12_CPU_DESCRIPTOR_HANDLE base = h.rtvHeap->GetCPUDescriptorHandleForHeapStart();
    UINT inc = g_dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    for (UINT i = 0; i < 2; i++) {
        if (h.bb[i]) { h.bb[i]->Release(); h.bb[i] = nullptr; }
        h.swap->GetBuffer(i, IID_PPV_ARGS(&h.bb[i]));
        h.rtv[i].ptr = base.ptr + (SIZE_T)i * inc;
        if (h.bb[i]) g_dev->CreateRenderTargetView(h.bb[i], nullptr, h.rtv[i]);
    }
}
static void BkGpuWait(FormHost& h) {        // GPU işi bitene dek bekle (kaynak güvenliği)
    if (h.fence && h.fenceEv && h.fence->GetCompletedValue() < h.fenceVal) {
        h.fence->SetEventOnCompletion(h.fenceVal, h.fenceEv);
        WaitForSingleObject(h.fenceEv, 2000);
    }
}
static bool BkHostCreate(FormHost& h, int w, int ht) {
    (void)w; (void)ht;
    IDXGIFactory4* fac = nullptr;
    bool ok = false;
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&fac)))) {
        DXGI_SWAP_CHAIN_DESC1 scd = {};     // DX12 = FLIP modeli ZORUNLU
        scd.BufferCount = 2;
        scd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        scd.SampleDesc.Count = 1;
        scd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        IDXGISwapChain1* sc1 = nullptr;
        if (SUCCEEDED(fac->CreateSwapChainForHwnd(g_queue, h.hwnd, &scd, nullptr, nullptr, &sc1))) {
            if (SUCCEEDED(sc1->QueryInterface(IID_PPV_ARGS(&h.swap)))) ok = true;
            sc1->Release();
        }
        fac->Release();
    }
    if (!ok) return false;
    D3D12_DESCRIPTOR_HEAP_DESC hd = {};
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    hd.NumDescriptors = 2;
    if (FAILED(g_dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&h.rtvHeap)))) return false;
    BkRtvCreate(h);
    for (UINT i = 0; i < 2; i++)
        if (FAILED(g_dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&h.alloc[i])))) return false;
    if (FAILED(g_dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, h.alloc[0], nullptr, IID_PPV_ARGS(&h.cmd)))) return false;
    h.cmd->Close();                         // kayıt kapalı başlar (karede Reset açar)
    if (FAILED(g_dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&h.fence)))) return false;
    h.fenceEv = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    h.fenceVal = 0;
    return h.fenceEv != nullptr;
}
static void BkHostCleanup(FormHost& h) {
    BkGpuWait(h);
    if (h.fenceEv) { CloseHandle(h.fenceEv); h.fenceEv = nullptr; }
    if (h.fence) { h.fence->Release(); h.fence = nullptr; }
    if (h.cmd) { h.cmd->Release(); h.cmd = nullptr; }
    for (int i = 0; i < 2; i++) if (h.alloc[i]) { h.alloc[i]->Release(); h.alloc[i] = nullptr; }
    for (int i = 0; i < 2; i++) if (h.bb[i]) { h.bb[i]->Release(); h.bb[i] = nullptr; }
    if (h.rtvHeap) { h.rtvHeap->Release(); h.rtvHeap = nullptr; }
    if (h.swap) { h.swap->Release(); h.swap = nullptr; }
}
static void BkImguiInit(FormHost&) {
    ImGui_ImplDX12_InitInfo ii = {};        // v1.91 InitInfo API'si
    ii.Device = g_dev;
    ii.CommandQueue = g_queue;
    ii.NumFramesInFlight = 2;
    ii.RTVFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
    ii.DSVFormat = DXGI_FORMAT_UNKNOWN;
    ii.SrvDescriptorHeap = g_srvHeap;
    ii.SrvDescriptorAllocFn = BkSrvAlloc;   // font dokusu SRV'si paylaşılan yığından
    ii.SrvDescriptorFreeFn = BkSrvFree;
    ImGui_ImplDX12_Init(&ii);
}
static void BkImguiShutdown() { ImGui_ImplDX12_Shutdown(); }
static void BkResize(FormHost& h) {
    if (!h.swap) { h.rw = h.rh = 0; return; }
    BkGpuWait(h);                           // arka tamponlar canlıyken boyutlandırılamaz
    for (int i = 0; i < 2; i++) if (h.bb[i]) { h.bb[i]->Release(); h.bb[i] = nullptr; }
    h.swap->ResizeBuffers(0, h.rw, h.rh, DXGI_FORMAT_UNKNOWN, 0);
    h.rw = h.rh = 0;
    BkRtvCreate(h);
}
static void BkFrameBegin(FormHost& h) {
    BkGpuWait(h);                           // ayırıcı yeniden kullanılmadan önce bekle
    UINT bi = h.swap->GetCurrentBackBufferIndex();
    h.alloc[bi]->Reset();
    h.cmd->Reset(h.alloc[bi], nullptr);
    h.cmd->SetDescriptorHeaps(1, &g_srvHeap);   // font SRV'si (RenderDrawData öncesi zorunlu)
    ImGui_ImplDX12_NewFrame();
}
static void BkFrameRender(FormHost& h) {
    UINT bi = h.swap->GetCurrentBackBufferIndex();
    D3D12_RESOURCE_BARRIER b1 = {};         // PRESENT → RENDER_TARGET
    b1.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b1.Transition.pResource = h.bb[bi];
    b1.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
    b1.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    b1.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    h.cmd->ResourceBarrier(1, &b1);
    const float clear[] = { 0.08f, 0.09f, 0.12f, 1.00f };
    h.cmd->OMSetRenderTargets(1, &h.rtv[bi], FALSE, nullptr);
    h.cmd->ClearRenderTargetView(h.rtv[bi], clear, 0, nullptr);
    ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), h.cmd);
    D3D12_RESOURCE_BARRIER b2 = {};         // RENDER_TARGET → PRESENT
    b2.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b2.Transition.pResource = h.bb[bi];
    b2.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    b2.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
    b2.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    h.cmd->ResourceBarrier(1, &b2);
    h.cmd->Close();
    ID3D12CommandList* lists[1] = { h.cmd };
    g_queue->ExecuteCommandLists(1, lists);
    g_queue->Signal(h.fence, ++h.fenceVal);
    h.swap->Present(1, 0);
}
static void BkGlobalCleanup() {
    if (g_srvHeap) { g_srvHeap->Release(); g_srvHeap = nullptr; }
    if (g_queue) { g_queue->Release(); g_queue = nullptr; }
    if (g_dev) { g_dev->Release(); g_dev = nullptr; }
    g_srvInc = g_srvNext = 0;
}
)DLLC12";

// ---- DX8 (ÖZEL ÇİZER: sabit-işlev D3D8 — vtable ABI, başlık YOK) -------------
static const char* kDllBkInc8 = R"DLLBK8(
// DirectX 8: ImGui backend'i YOK — dllmain.cpp içindeki özel sabit-işlev çizer
// (Bk* işlevleri aşağıda). d3d8.h modern Windows SDK'da bulunmadığından
// d3d8.dll DİNAMİK yüklenir; çağrılar vtable slotlarıyla yapılır.
// Slotlar resmi d3d8.h ABI'sinden (mingw-w64 d3d8.h ile birebir doğrulandı;
// mt2hook v2.4 + sahne bloğunun GERÇEK oyunda kanıtlanmış tablosu):
//   IDirect3D8         : CreateDevice=15
//   IDirect3DDevice8   : Present=15 Reset=14 CreateTexture=20 BeginScene=34
//                        EndScene=35 Clear=36 SetViewport=40 GetViewport=41
//                        SetRenderState=50 GetRenderState=51 GetTexture=60
//                        SetTexture=61 SetTSS=63 DrawPrimitiveUP=72
//                        SetVertexShader=76 SetPixelShader=88
//   IDirect3DTexture8  : LockRect=16 UnlockRect=17
)DLLBK8";
static const char* kDllBkHost8 = R"DLLH8(
    void* d8dev = nullptr;                   // IDirect3DDevice8 (bu pencerenin cihazı)
    void* d8fontTex = nullptr;               // font dokusu (MANAGED havuz — Reset'e dayanıklı)
)DLLH8";
static const char* kDllBkCode8 = R"DLLC8(
// ---- v8.4 DX8: kendi D3D8 cihazı — mt2hook v2.4/sahne tekniği ----------------
static HMODULE g_d8dll = nullptr;
static void*   g_d3d8 = nullptr;             // IDirect3D8 fabrikası
static bool CreateDevice() {
    if (g_d3d8) return true;
    if (!g_d8dll) g_d8dll = LoadLibraryA("d3d8.dll");
    if (!g_d8dll) return false;
    FARPROC fp = GetProcAddress(g_d8dll, "Direct3DCreate8");
    if (!fp) return false;
    g_d3d8 = ((void* (__stdcall*)(unsigned))fp)(220u);   // D3D_SDK_VERSION (d3d8)
    return g_d3d8 != nullptr;
}
static bool BkGlobalReady() { return g_d3d8 != nullptr; }
static void BkGlobalCleanup() {
    if (g_d3d8) { ((unsigned long (__stdcall*)(void*))(*(void***)g_d3d8)[2])(g_d3d8); g_d3d8 = nullptr; }
    if (g_d8dll) { FreeLibrary(g_d8dll); g_d8dll = nullptr; }
}
// D3DPRESENT_PARAMETERS (d3d8types.h) — alan sırası ABI; x86/x64 aynı önek
struct D8PP {
    unsigned long Width, Height, BackBufferFormat, BackBufferCount, MultiSampleType,
                  SwapEffect;
    void* hDeviceWindow;
    unsigned long Windowed, EnableAutoDepthStencil, AutoDepthStencilFormat, Flags,
                  FullScreen_RefreshRateInHz, FullScreen_PresentationInterval;
};
static D8PP D8PPMake(HWND wnd, unsigned w, unsigned h) {
    D8PP pp = {};                            // tamamı sıfır (bilinmeyen alanlar 0)
    pp.Width = w;
    pp.Height = h;
    pp.BackBufferFormat = 21;                // D3DFMT_X8R8G8B8 ('unknown'ı reddeden sürücüler var)
    pp.SwapEffect = 1;                       // D3DSWAPEFFECT_DISCARD
    pp.hDeviceWindow = wnd;
    pp.Windowed = 1;
    return pp;
}
// ---- cihaz çağrı kısayolları (COM stdcall: this ilk argüman) -----------------
static long D8RS(void* d, unsigned long st, unsigned long v) {
    return ((long (__stdcall*)(void*, unsigned long, unsigned long))(*(void***)d)[50])(d, st, v);
}
static long D8GetRS(void* d, unsigned long st, unsigned long* v) {
    return ((long (__stdcall*)(void*, unsigned long, unsigned long*))(*(void***)d)[51])(d, st, v);
}
static long D8SetTex(void* d, unsigned st, void* t) {
    return ((long (__stdcall*)(void*, unsigned, void*))(*(void***)d)[61])(d, st, t);
}
// v8.5: hr döndürür — PURE cihazda başarısız Get'in değeri geri KOYULMAZ
static long D8GetTexHR(void* d, unsigned st, void** out) {
    *out = nullptr;
    return ((long (__stdcall*)(void*, unsigned, void**))(*(void***)d)[60])(d, st, out);
}
static long D8SetTSS(void* d, unsigned st, unsigned long ty, unsigned long v) {
    return ((long (__stdcall*)(void*, unsigned, unsigned long, unsigned long))(*(void***)d)[63])(d, st, ty, v);
}
static long D8GetTSS(void* d, unsigned st, unsigned long ty, unsigned long* v) {
    return ((long (__stdcall*)(void*, unsigned, unsigned long, unsigned long*))(*(void***)d)[62])(d, st, ty, v);
}
static long D8SetVp(void* d, const void* vp) {
    return ((long (__stdcall*)(void*, const void*))(*(void***)d)[40])(d, vp);
}
static long D8GetVp(void* d, void* vp) {
    return ((long (__stdcall*)(void*, void*))(*(void***)d)[41])(d, vp);
}
static long D8DrawUP(void* d, unsigned long pt, unsigned n, const void* vtx, unsigned stride) {
    return ((long (__stdcall*)(void*, unsigned long, unsigned, const void*, unsigned))(*(void***)d)[72])(d, pt, n, vtx, stride);
}
static long D8SetVS(void* d, unsigned long h) {
    return ((long (__stdcall*)(void*, unsigned long))(*(void***)d)[76])(d, h);
}
static long D8GetVS(void* d, unsigned long* h) {
    return ((long (__stdcall*)(void*, unsigned long*))(*(void***)d)[77])(d, h);
}
static long D8SetPS(void* d, unsigned long h) {
    return ((long (__stdcall*)(void*, unsigned long))(*(void***)d)[88])(d, h);
}
static long D8GetPS(void* d, unsigned long* h) {
    return ((long (__stdcall*)(void*, unsigned long*))(*(void***)d)[89])(d, h);
}
// ---- sabitler (d3d8types.h — D3D8/D3D9'da AYNI değerler) ---------------------
static const unsigned long D8RS_ZENABLE=7, D8RS_ZWRITE=14, D8RS_ALPHATEST=15,
    D8RS_SRCBLEND=19, D8RS_DESTBLEND=20, D8RS_CULLMODE=22, D8RS_ALPHABLEND=27, D8RS_LIGHTING=137;
static const unsigned long D8TSS_COLOROP=1, D8TSS_COLORARG1=2, D8TSS_COLORARG2=3,
    D8TSS_ALPHAOP=4, D8TSS_ALPHAARG1=5, D8TSS_ALPHAARG2=6;
static const unsigned long D8TA_DIFFUSE=0, D8TA_TEXTURE=2, D8TOP_MODULATE=4;
static const unsigned long D8BLEND_SRCALPHA=5, D8BLEND_INVSRCALPHA=6;
static const unsigned long D8FVF_TL = 0x4u | 0x40u | 0x100u;   // XYZRHW|DIFFUSE|TEX1
static const unsigned long D8PT_TRI = 4;                        // D3DPT_TRIANGLELIST
// ---- font dokusu (CreateTexture=20 + LockRect=16/UnlockRect=17) --------------
struct D8LockedRect { long Pitch; void* pBits; };
static bool D8EnsureFont(FormHost& h) {
    if (h.d8fontTex) return true;
    if (!h.d8dev) return false;
    ImGuiIO& io = ImGui::GetIO();
    unsigned char* px = nullptr; int w = 0, ht = 0;
    io.Fonts->GetTexDataAsRGBA32(&px, &w, &ht);
    if (!px || w <= 0 || ht <= 0) return false;
    void* tex = nullptr;
    long hr = ((long (__stdcall*)(void*, unsigned, unsigned, unsigned, unsigned long, unsigned long, unsigned long, void**))
               (*(void***)h.d8dev)[20])(h.d8dev, (unsigned)w, (unsigned)ht, 1, 0, 21, 1, &tex);
    if (hr != 0 || !tex) return false;
    D8LockedRect lr = { 0, nullptr };
    hr = ((long (__stdcall*)(void*, unsigned, D8LockedRect*, const void*, unsigned long))
          (*(void***)tex)[16])(tex, 0, &lr, nullptr, 0);
    if (hr == 0 && lr.pBits) {
        for (int y = 0; y < ht; y++) {      // RGBA → ARGB (R/B bayt takası)
            unsigned char* s = px + (size_t)y * w * 4;
            unsigned char* d = (unsigned char*)lr.pBits + (size_t)y * lr.Pitch;
            for (int x = 0; x < w; x++) {
                d[x*4+0] = s[x*4+2]; d[x*4+1] = s[x*4+1];
                d[x*4+2] = s[x*4+0]; d[x*4+3] = s[x*4+3];
            }
        }
        ((long (__stdcall*)(void*, unsigned))(*(void***)tex)[17])(tex, 0);
    }
    io.Fonts->SetTexID((ImTextureID)tex);
    h.d8fontTex = tex;
    return true;
}
// ---- sabit-işlev çizer ("kırmızı kutu" tekniğinin ImGui'li hali) --------------
struct D8Vtx { float x, y, z, rhw; unsigned long c; float u, v; };
struct D8Vp  { unsigned long x, y, w, h; float z0, z1; };    // D3DVIEWPORT8 düzeni
static unsigned long D8Argb(unsigned int c) {  // ImGui 0xAABBGGRR → D3DCOLOR 0xAARRGGBB
    return ((c & 0xFF00FF00u)) | ((c & 0x00FF0000u) >> 16) | ((c & 0x000000FFu) << 16);
}
static void D8DrawIm(FormHost& h, ImDrawData* dd) {
    if (!dd || !dd->Valid || !h.d8fontTex || !h.d8dev) return;
    void* dev = h.d8dev;
    // ---- 1) durumu KAYDET (v8.5: Get* dönüş değeri DENETLENİR — PURE cihaz
    //          güvenliği; başarısız okunan durum GERİ KOYULMAZ) ----
    unsigned long oZE=0,oZW=0,oAT=0,oAB=0,oSB=0,oDB=0,oCU=0,oLi=0;
    bool hZE=false,hZW=false,hAT=false,hAB=false,hSB=false,hDB=false,hCU=false,hLi=false;
    unsigned long ocop=0,oca1=0,oca2=0,oaop=0,oaa1=0,oaa2=0,oVS=0,oPS=0;
    bool hop=false,ha1=false,ha2=false,haop=false,hap1=false,hap2=false;
    bool hVS=false,hPS=false;
    void* oTex0 = nullptr; bool hTex0 = false;
    D8Vp oVp = { 0, 0, 0, 0, 0.0f, 1.0f }; bool hVp = false;
    hZE = D8GetRS(dev, D8RS_ZENABLE, &oZE) == 0;     hZW = D8GetRS(dev, D8RS_ZWRITE, &oZW) == 0;
    hAT = D8GetRS(dev, D8RS_ALPHATEST, &oAT) == 0;   hAB = D8GetRS(dev, D8RS_ALPHABLEND, &oAB) == 0;
    hSB = D8GetRS(dev, D8RS_SRCBLEND, &oSB) == 0;    hDB = D8GetRS(dev, D8RS_DESTBLEND, &oDB) == 0;
    hCU = D8GetRS(dev, D8RS_CULLMODE, &oCU) == 0;    hLi = D8GetRS(dev, D8RS_LIGHTING, &oLi) == 0;
    hop = D8GetTSS(dev, 0, D8TSS_COLOROP, &ocop) == 0;    ha1 = D8GetTSS(dev, 0, D8TSS_COLORARG1, &oca1) == 0;
    ha2 = D8GetTSS(dev, 0, D8TSS_COLORARG2, &oca2) == 0;  haop = D8GetTSS(dev, 0, D8TSS_ALPHAOP, &oaop) == 0;
    hap1 = D8GetTSS(dev, 0, D8TSS_ALPHAARG1, &oaa1) == 0; hap2 = D8GetTSS(dev, 0, D8TSS_ALPHAARG2, &oaa2) == 0;
    hTex0 = D8GetTexHR(dev, 0, &oTex0) == 0;
    hVS = D8GetVS(dev, &oVS) == 0; hPS = D8GetPS(dev, &oPS) == 0;
    hVp = D8GetVp(dev, &oVp) == 0;
    // ---- 2) overlay durumu ----
    D8RS(dev, D8RS_ZENABLE, 0);          D8RS(dev, D8RS_ZWRITE, 0);
    D8RS(dev, D8RS_ALPHATEST, 0);        D8RS(dev, D8RS_ALPHABLEND, 1);
    D8RS(dev, D8RS_SRCBLEND, D8BLEND_SRCALPHA);
    D8RS(dev, D8RS_DESTBLEND, D8BLEND_INVSRCALPHA);
    D8RS(dev, D8RS_CULLMODE, 1);         D8RS(dev, D8RS_LIGHTING, 0);
    D8SetTex(dev, 0, h.d8fontTex);
    D8SetTSS(dev, 0, D8TSS_COLOROP, D8TOP_MODULATE);
    D8SetTSS(dev, 0, D8TSS_COLORARG1, D8TA_TEXTURE);
    D8SetTSS(dev, 0, D8TSS_COLORARG2, D8TA_DIFFUSE);
    D8SetTSS(dev, 0, D8TSS_ALPHAOP, D8TOP_MODULATE);
    D8SetTSS(dev, 0, D8TSS_ALPHAARG1, D8TA_TEXTURE);
    D8SetTSS(dev, 0, D8TSS_ALPHAARG2, D8TA_DIFFUSE);
    D8SetPS(dev, 0);
    D8SetVS(dev, D8FVF_TL);              // D3D8: FVF doğrudan SetVertexShader'a
    // ---- 3) çiz (fixed-function TL) ----
    for (int n = 0; n < dd->CmdListsCount; n++) {
        const ImDrawList* dl = dd->CmdLists[n];
        const ImDrawIdx* idx = dl->IdxBuffer.Data;
        const ImDrawVert* vtx = dl->VtxBuffer.Data;
        static std::vector<D8Vtx> vbuf;
        vbuf.clear();
        int vstart = 0;
        for (int ci = 0; ci < (int)dl->CmdBuffer.size(); ci++) {
            const ImDrawCmd& c = dl->CmdBuffer[ci];
            if (c.UserCallback) { c.UserCallback(dl, &c); continue; }
            // PENCERE KIRPMA = SetViewport (D3D8'de scissor YOK — dx8 overlay tekniği)
            long cx0 = (long)c.ClipRect.x, cy0 = (long)c.ClipRect.y;
            long cx1 = (long)c.ClipRect.z, cy1 = (long)c.ClipRect.w;
            if (cx1 > cx0 && cy1 > cy0 && c.ElemCount >= 3) {
                if (cx0 < 0) { cx1 += cx0; cx0 = 0; }
                if (cy0 < 0) { cy1 += cy0; cy0 = 0; }
                if (cx1 > 0 && cy1 > 0) {
                    D8Vp vp = { (unsigned long)cx0, (unsigned long)cy0,
                                (unsigned long)cx1 - (unsigned long)cx0,
                                (unsigned long)cy1 - (unsigned long)cy0, 0.0f, 1.0f };
                    if (D8SetVp(dev, &vp) != 0) D8SetVp(dev, &oVp);   // sığmadıysa tam ekran
                    for (unsigned k = 0; k + 3 <= c.ElemCount; k += 3) {
                        for (int q = 0; q < 3; q++) {
                            const ImDrawVert& sv = vtx[idx[c.IdxOffset + k + q]];
                            D8Vtx dv;
                            dv.x = sv.pos.x; dv.y = sv.pos.y; dv.z = 0.0f; dv.rhw = 1.0f;
                            dv.c = D8Argb(sv.col); dv.u = sv.uv.x; dv.v = sv.uv.y;
                            vbuf.push_back(dv);
                        }
                    }
                    // v8.5: parçalı DrawUP (D3D8 üçgen sınırı — çöküş koruması)
                    unsigned triTotal = (unsigned)(vbuf.size() - (size_t)vstart) / 3;
                    const D8Vtx* base = &vbuf[(size_t)vstart];
                    for (unsigned t0 = 0; t0 < triTotal; t0 += 8192) {
                        unsigned nn = triTotal - t0; if (nn > 8192) nn = 8192;
                        D8DrawUP(dev, D8PT_TRI, nn, base + (size_t)t0 * 3, sizeof(D8Vtx));
                    }
                }
            }
            vstart = (int)vbuf.size();
        }
    }
    // ---- 4) durumu GERİ KOY (v8.5: yalnız başarıyla okunanlar + referans
    //          düzgün bırakılır — GetTexture AddRef'ler, biz Release ederiz) ----
    if (hZE) D8RS(dev, D8RS_ZENABLE, oZE);
    if (hZW) D8RS(dev, D8RS_ZWRITE, oZW);
    if (hAT) D8RS(dev, D8RS_ALPHATEST, oAT);
    if (hAB) D8RS(dev, D8RS_ALPHABLEND, oAB);
    if (hSB) D8RS(dev, D8RS_SRCBLEND, oSB);
    if (hDB) D8RS(dev, D8RS_DESTBLEND, oDB);
    if (hCU) D8RS(dev, D8RS_CULLMODE, oCU);
    if (hLi) D8RS(dev, D8RS_LIGHTING, oLi);
    if (hop)  D8SetTSS(dev, 0, D8TSS_COLOROP, ocop);
    if (ha1)  D8SetTSS(dev, 0, D8TSS_COLORARG1, oca1);
    if (ha2)  D8SetTSS(dev, 0, D8TSS_COLORARG2, oca2);
    if (haop) D8SetTSS(dev, 0, D8TSS_ALPHAOP, oaop);
    if (hap1) D8SetTSS(dev, 0, D8TSS_ALPHAARG1, oaa1);
    if (hap2) D8SetTSS(dev, 0, D8TSS_ALPHAARG2, oaa2);
    if (hTex0 && oTex0) {
        D8SetTex(dev, 0, oTex0);
        ((unsigned long (__stdcall*)(void*))(*(void***)oTex0)[2])(oTex0);   // AddRef'i bırak
    }
    if (hVS) D8SetVS(dev, oVS);
    if (hPS) D8SetPS(dev, oPS);
    if (hVp) D8SetVp(dev, &oVp);
}
static bool BkHostCreate(FormHost& h, int w, int ht) {
    if (!g_d3d8) return false;
    D8PP pp = D8PPMake(h.hwnd, (unsigned)w, (unsigned)ht);
    void* dev = nullptr;
    // IDirect3D8::CreateDevice = 15; HAL(1) → SW(3) (REF modern Windows'ta yok)
    static const unsigned long types[2] = { 1 /*D3DDEVTYPE_HAL*/, 3 /*D3DDEVTYPE_SW*/ };
    for (int t = 0; t < 2 && !dev; t++)
        ((long (__stdcall*)(void*, unsigned, unsigned long, HWND, unsigned long, void*, void**))
         (*(void***)g_d3d8)[15])(g_d3d8, 0 /*D3DADAPTER_DEFAULT*/, types[t], h.hwnd,
                                 0x20u /*D3DCREATE_SOFTWARE_VERTEXPROCESSING*/, &pp, &dev);
    if (!dev) return false;
    h.d8dev = dev;
    return true;
}
static void BkHostCleanup(FormHost& h) {
    if (h.d8fontTex) { ((unsigned long (__stdcall*)(void*))(*(void***)h.d8fontTex)[2])(h.d8fontTex); h.d8fontTex = nullptr; }
    if (h.d8dev) { ((unsigned long (__stdcall*)(void*))(*(void***)h.d8dev)[2])(h.d8dev); h.d8dev = nullptr; }
}
static void BkImguiInit(FormHost&) {}     // ImGui backend yok — win32 + özel çizer
static void BkImguiShutdown() {}
static void BkResize(FormHost& h) {
    if (!h.d8dev) { h.rw = h.rh = 0; return; }
    RECT rc; GetClientRect(h.hwnd, &rc);
    D8PP pp = D8PPMake(h.hwnd, (unsigned)(rc.right - rc.left), (unsigned)(rc.bottom - rc.top));
    // Reset = 14 (font dokusu MANAGED havuzda → Reset'e dayanıklı)
    ((long (__stdcall*)(void*, void*))(*(void***)h.d8dev)[14])(h.d8dev, &pp);
    h.rw = h.rh = 0;
}
static void BkFrameBegin(FormHost&) {}    // renderer NewFrame yok (win32 yeterli)
static void BkFrameRender(FormHost& h) {
    if (!h.d8dev) return;
    void* dev = h.d8dev;
    // Clear = 36: (Count=0, pRects=0, Flags=1 D3DCLEAR_TARGET, Renk, Z, Stencil)
    ((long (__stdcall*)(void*, unsigned long, const void*, unsigned long, unsigned long, float, unsigned long))
     (*(void***)dev)[36])(dev, 0, nullptr, 1, 0xFF14161Dul, 1.0f, 0);
    // BeginScene = 34 → çiz → EndScene = 35 → Present = 15
    ((long (__stdcall*)(void*))(*(void***)dev)[34])(dev);
    D8EnsureFont(h);
    if (h.d8fontTex) D8DrawIm(h, ImGui::GetDrawData());
    ((long (__stdcall*)(void*))(*(void***)dev)[35])(dev);
    ((long (__stdcall*)(void*, const void*, const void*, HWND, const void*))(*(void***)dev)[15])
        (dev, nullptr, nullptr, nullptr, nullptr);
}
)DLLC8";

// ---- tablo (EditorBackend değerine göre; OPENGL3-DLL → DX11 bloğu) -----------
static const DllBk kDllBkTable[] = {
    /* DX11=0 */    { kDllBkInc11, kDllBkHost11, kDllBkCode11 },
    /* DX9=1  */    { kDllBkInc9,  kDllBkHost9,  kDllBkCode9  },
    /* DX10=2 */    { kDllBkInc10, kDllBkHost10, kDllBkCode10 },
    /* DX12=3 */    { kDllBkInc12, kDllBkHost12, kDllBkCode12 },
    /* OPENGL3=4 */ { kDllBkInc11, kDllBkHost11, kDllBkCode11 },  // DLL'de DX11 kullanılır
    /* DX8=5  */    { kDllBkInc8,  kDllBkHost8,  kDllBkCode8  },
};
static const DllBk& DllBkOf(int backend) {
    static const DllBk dx11bk = { kDllBkInc11, kDllBkHost11, kDllBkCode11 };
    if (backend < 0 || backend > 5) return dx11bk;
    return kDllBkTable[backend];
}

std::string EmitMainCpp() {
    // v7.7 "Proje: DLL" → dllmain.cpp şablonu (enjeksiyon modu; INSERT aç/kapa;
    // imod_start/stop). v7.8: Panel: YOK → her form BAĞIMSIZ pencerede (konağın
    // penceresinin dışına sürüklenebilir); Panel: VAR → formlar KONAĞIN (oyun)
    // penceresi İÇİNDE hapsolur (ek panel penceresi YOKTUR).
    // EXE → seçili backend şablonu (Panel: VAR/YOK anahtarla).
    // v8.4: ProdBackend — EXE'de DX8→DX11 düşer; kBackendMain dizisi 0..4.
    int pb = ProdBackend();
    std::string s = forms::ProjectDll() ? kMainDll : kBackendMain[pb >= 0 && pb <= 4 ? pb : 0];
    std::string themeCall = theme::GenThemeApiCall(g_settings.themeId);
    // v8.4 — DLL backend blokları: __DLLBKINC__/__DLLHOSTBK__/__DLLBK__
    // (dx8/dx9/dx10/dx11/dx12 — seçili motora göre; sahne modu her varyatta
    // oyunun motorunu OTOMATİK yakalar, bu blok yalnız KENDİ pencereleri çizer)
    if (forms::ProjectDll()) {
        const DllBk& bk = DllBkOf(pb);
        auto PutBk = [&s](const char* ph, const char* val) {
            std::string p(ph), v(val);
            size_t q;
            while ((q = s.find(p)) != std::string::npos) s.replace(q, p.size(), v);
        };
        PutBk("__DLLBKINC__", bk.inc);
        PutBk("__DLLHOSTBK__", bk.host);
        PutBk("__DLLBK__", bk.code);
    } else {
        // EXE'de yer tutucu kalmamalı (kMainDll kullanılmadı — güvenlik)
        for (const char* ph : { "__DLLBKINC__", "__DLLHOSTBK__", "__DLLBK__" })
            for (size_t q = 0; (q = s.find(ph)) != std::string::npos; )
                s.replace(q, strlen(ph), "");
    }
    // v8.0 — "Panel: SCENE": sahne bloğu + F9 gövdesi (yalnız DLL + SCENE'de).
    // BURADA yapılır: __THEMECALL__ döngüsü (aşağıda) bundan SONRA çalışır →
    // bloğun içindeki __THEMECALL__ de işlenir. SCENE olmayanlar: blok boş,
    // F9 = v7.9 gövdesi (birebir) — davranış KORUNUR.
    {
        bool sc = forms::ProjectDll() && forms::PanelScene();
        for (size_t q = 0; (q = s.find("__SCENEBLOCK__")) != std::string::npos; )
            s.replace(q, 14, sc ? kSceneBlock : "");
        for (size_t q = 0; (q = s.find("__F9BODY__")) != std::string::npos; )
            s.replace(q, 10, sc ? kF9Scene : kF9V79);
        for (size_t q = 0; (q = s.find("__SCENEPEND__")) != std::string::npos; )
            s.replace(q, 13, sc ? kScenePend : "");
        for (size_t q = 0; (q = s.find("__SCENESTAT__")) != std::string::npos; )
            s.replace(q, 13, sc ? kSceneStat : "");
        for (size_t q = 0; (q = s.find("__SCENERESCUE__")) != std::string::npos; )
            s.replace(q, 15, sc ? kSceneRescue : "");
        for (size_t q = 0; (q = s.find("__SCENEFOREN__")) != std::string::npos; )
            s.replace(q, 14, sc ? "        ScDbgInit();                       // v8.6: debug log + ÇÖKÜŞ ADLİ BİLİMİ (VEH+SUEF) — İLK İŞ" : "");
        for (size_t q = 0; (q = s.find("__SCENEFORENOFF__")) != std::string::npos; )
            s.replace(q, 17, sc ? "        ScDbgDetach();                     // v8.6: SUEF zincirini geri ver + kapanış satırı" : "");
        for (size_t q = 0; (q = s.find("__SCENESHUT__")) != std::string::npos; )
            s.replace(q, 13, sc ? "    SceneShutdown();" : "");
    }
    size_t p;
    while ((p = s.find("__THEMECALL__")) != std::string::npos)
        s.replace(p, 13, themeCall.empty() ? "ImGui::StyleColorsDark();" : "    " + themeCall);
    // v7.6 — açılış formu + panel modu yer tutucuları:
    //   __STARTFORM__/__STARTVAR__ : editörde "açılış formu" işaretlenen form
    //   __STARTW__/__STARTH__      : o formun TASARIM boyutu (WYSIWYG açılış)
    //   __STARTTITLE__             : o formun başlığı (Panel:YOK → pencere başlığı)
    //   __OWNWINDOW__              : "Panel: YOK" mu (form kendi ÇERÇEVESİZ penceresinde)
    //   __APPW__/__APPH__          : pencere istemci boyutu (VAR: 1280x800 konak / YOK: tasarım)
    {
        int si = forms::StartupIndex();
        forms::FormEntry* sf = forms::At(si >= 0 ? (size_t)si : 0);
        if (!sf) sf = forms::At(0);
        std::string sname = sf ? sf->name : "Form1";
        std::string svar = LowerFirst(sname);
        int sw = 430, sh = 460;
        std::string stitle = sname;
        if (sf) {
            sw = sf->model.formW;  sh = sf->model.formH;
            auto it = sf->model.formProps.find("Text");
            if (it != sf->model.formProps.end() && !it->second.empty()) stitle = it->second;
        }
        if (sw < 200) sw = 200;
        if (sh < 120) sh = 120;
        bool own = !forms::PanelApp();   // v7.5: VAR = konak pencere; YOK = kendi penceresi
        auto Put = [&s](const std::string& ph, const std::string& val) {
            size_t q;
            while ((q = s.find(ph)) != std::string::npos) s.replace(q, ph.size(), val);
        };
        Put("__STARTFORM__", sname);
        Put("__STARTVAR__", svar);
        Put("__STARTW__", std::to_string(sw));
        Put("__STARTH__", std::to_string(sh));
        Put("__STARTTITLE__", EscCppUtf8(stitle));
        if (forms::ProjectDll() && forms::PanelScene()) own = true;   // v8.0: SCENE — F9 çıkış tarafı YOK pencereleri
        Put("__OWNWINDOW__", own ? "true" : "false");
        Put("__SCENESTART__", (forms::ProjectDll() && forms::PanelScene()) ? "true" : "false");   // v8.0
        Put("__APPW__", std::to_string(own ? sw : 1280));
        Put("__APPH__", std::to_string(own ? sh : 800));
    }
    // v8.4 DÜZELTMESİ — SDK modunda imgui_impl_* başlıkları %APPDATA%\imgui_sdk
    // \include\backends klasöründe DÜZ adla durur ("imgui_impl_win32.h");
    // şablondaki "imgui/backends/" öneki YEREL mod içindir (projedeki imgui\
    // klasörü). SDK derlemesinde önek sıyırılır — aksi halde
    // <sdk>\include\imgui\backends\... aranır ve DERLENMEZDI. Kullanıcının
    // v7.7'den beri derlenen projeleri de düz ad kullanıyordu.
    if (g_settings.useSdk && !SdkRootNow().empty()) {
        static const char* pre = "#include \"imgui/backends/";
        for (size_t q = 0; (q = s.find(pre)) != std::string::npos; )
            s.erase(q + 10, 15);              // "imgui/backends/" (15 karakter) sıyır
    }
    return s;
}

// ---------------------------------------------------------------------------
//  .sln / .vcxproj / mingw betiği
// v7: VS yıl seçimi — sln başlığı ve PlatformToolset seçime uyar
static const char* ToolsetOf(int year) {
    if (year == 2017) return "v141";
    if (year == 2022) return "v143";
    return "v142";                          // VS2019 (varsayılan)
}
static int SlnVerOf(int year) {
    if (year == 2017) return 15;
    if (year == 2022) return 17;
    return 16;                              // VS2019
}
static std::string SdkRootNow() {
    if (!g_settings.sdkRoot.empty()) return g_settings.sdkRoot;
    // gec çözümümleme: sdkint başlığı buraya çekmek istemiyoruz — çevresel
    // yedek: APPDATA (sdkint::SdkRoot ile aynı mantık)
    const char* ad = getenv("APPDATA");
    if (ad && *ad) {
        std::string r(ad);
        while (!r.empty() && (r.back() == '\\' || r.back() == '/')) r.pop_back();
        if (!r.empty()) return JoinPathA(r, "imgui_sdk");
    }
    return "";
}
std::string EmitSln(const std::string& pn) {
    std::string guid = "8BC9CEB8-8B4A-11D0-8D11-00A0C91BC942"; // VC++ proje tipi
    int vsv = SlnVerOf(g_settings.vsYear);
    std::ostringstream o;
    o << "Microsoft Visual Studio Solution File, Format Version 12.00\n";
    o << "# Visual Studio Version " << vsv << "\nVisualStudioVersion = " << vsv << ".0.30330.148\n";
    o << "Project(\"{" << guid << "}\") = \"" << pn << "\", \"" << pn << ".vcxproj\", \"{A1B2C3D4-E5F6-4A5B-8C9D-0E1F2A3B4C5D}\"\nEndProject\n";
    o << "Global\n\tGlobalSection(SolutionConfigurationPlatforms) = preSolution\n";
    o << "\t\tDebug|x64 = Debug|x64\n\t\tRelease|x64 = Release|x64\n";
    o << "\t\tDebug|x86 = Debug|x86\n\t\tRelease|x86 = Release|x86\n";
    o << "\tEndGlobalSection\n";
    o << "\tGlobalSection(ProjectConfigurationPlatforms) = postSolution\n";
    o << "\t\t{A1B2C3D4-E5F6-4A5B-8C9D-0E1F2A3B4C5D}.Debug|x64.ActiveCfg = Debug|x64\n";
    o << "\t\t{A1B2C3D4-E5F6-4A5B-8C9D-0E1F2A3B4C5D}.Debug|x64.Build.0 = Debug|x64\n";
    o << "\t\t{A1B2C3D4-E5F6-4A5B-8C9D-0E1F2A3B4C5D}.Release|x64.ActiveCfg = Release|x64\n";
    o << "\t\t{A1B2C3D4-E5F6-4A5B-8C9D-0E1F2A3B4C5D}.Release|x64.Build.0 = Release|x64\n";
    o << "\t\t{A1B2C3D4-E5F6-4A5B-8C9D-0E1F2A3B4C5D}.Debug|x86.ActiveCfg = Debug|Win32\n";
    o << "\t\t{A1B2C3D4-E5F6-4A5B-8C9D-0E1F2A3B4C5D}.Debug|x86.Build.0 = Debug|Win32\n";
    o << "\t\t{A1B2C3D4-E5F6-4A5B-8C9D-0E1F2A3B4C5D}.Release|x86.ActiveCfg = Release|Win32\n";
    o << "\t\t{A1B2C3D4-E5F6-4A5B-8C9D-0E1F2A3B4C5D}.Release|x86.Build.0 = Release|Win32\n";
    o << "\tEndGlobalSection\n";
    o << "\tGlobalSection(SolutionProperties) = preSolution\n\t\tHideSolutionNode = FALSE\n\tEndGlobalSection\n";
    o << "EndGlobal\n";
    return o.str();
}

static std::string BackendLibsVcx() {
    switch ((EditorBackend)g_settings.backend) {
    case EditorBackend::DX9: return "d3d9.lib";
    case EditorBackend::DX10: return "d3d10.lib;d3dcompiler.lib";
    case EditorBackend::DX11: return "d3d11.lib;dxgi.lib;d3dcompiler.lib";
    case EditorBackend::DX12: return "d3d12.lib;dxgi.lib;d3dcompiler.lib";
    case EditorBackend::OPENGL3: return "opengl32.lib";
    case EditorBackend::DX8:  return DllBackendLibsVcx();   // v8.4 (yalnız DLL yolunda anlamlı)
    }
    return "d3d11.lib;dxgi.lib";
}
static std::string BackendImpl() {
    switch ((EditorBackend)g_settings.backend) {
    case EditorBackend::DX9: return "imgui_impl_dx9.cpp";
    case EditorBackend::DX10: return "imgui_impl_dx10.cpp";
    case EditorBackend::DX11: return "imgui_impl_dx11.cpp";
    case EditorBackend::DX12: return "imgui_impl_dx12.cpp";
    case EditorBackend::OPENGL3: return "imgui_impl_opengl3.cpp";
    case EditorBackend::DX8:  return DllBackendImpl();      // v8.4 (EXE yolunda ProdBackend zaten düşürür)
    }
    return "imgui_impl_dx11.cpp";
}

std::string EmitVcxproj(const std::string& pn) {
    bool sdk = g_settings.useSdk && !SdkRootNow().empty();
    bool dll = forms::ProjectDll();   // v7.7: DLL → DynamicLibrary + dllmain.cpp
    std::ostringstream o;
    o << "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n";
    o << "<Project DefaultTargets=\"Build\" ToolsVersion=\"16.0\" xmlns=\"http://schemas.microsoft.com/developer/msbuild/2003\">\n";
    o << "  <ItemGroup Label=\"ProjectConfigurations\">\n";
    o << "    <ProjectConfiguration Include=\"Debug|x64\">\n      <Configuration>Debug</Configuration>\n      <Platform>x64</Platform>\n    </ProjectConfiguration>\n";
    o << "    <ProjectConfiguration Include=\"Release|x64\">\n      <Configuration>Release</Configuration>\n      <Platform>x64</Platform>\n    </ProjectConfiguration>\n";
    o << "    <ProjectConfiguration Include=\"Debug|Win32\">\n      <Configuration>Debug</Configuration>\n      <Platform>Win32</Platform>\n    </ProjectConfiguration>\n";
    o << "    <ProjectConfiguration Include=\"Release|Win32\">\n      <Configuration>Release</Configuration>\n      <Platform>Win32</Platform>\n    </ProjectConfiguration>\n";
    o << "  </ItemGroup>\n";
    o << "  <PropertyGroup Label=\"Globals\">\n    <ProjectGuid>{A1B2C3D4-E5F6-4A5B-8C9D-0E1F2A3B4C5D}</ProjectGuid>\n";
    o << "    <RootNamespace>" << pn << "</RootNamespace>\n    <WindowsTargetPlatformVersion>10.0</WindowsTargetPlatformVersion>\n  </PropertyGroup>\n";
    // v7: SDK koku tek noktadan - %APPDATA%\imgui_sdk (kullanici makrosu)
    if (sdk) {
        o << "  <PropertyGroup Label=\"UserMacros\">\n";
        o << "    <ImGuiSdkRoot Condition=\"'$(ImGuiSdkRoot)' == ''\">$(APPDATA)\\imgui_sdk</ImGuiSdkRoot>\n";
        o << "  </PropertyGroup>\n";
    }
    o << "  <Import Project=\"$(VCTargetsPath)\\Microsoft.Cpp.Default.props\" />\n";
    const char* toolset = ToolsetOf(g_settings.vsYear);
    auto Cfg = [&](const char* cfg, const char* plat, bool debug) {
        o << "  <PropertyGroup Condition=\"'$(Configuration)|$(Platform)'=='" << cfg << "|" << plat << "'\" Label=\"Configuration\">\n";
        o << "    <ConfigurationType>" << (dll ? "DynamicLibrary" : "Application") << "</ConfigurationType>\n    <UseDebugLibraries>" << (debug ? "true" : "false") << "</UseDebugLibraries>\n";
        o << "    <PlatformToolset>" << toolset << "</PlatformToolset>\n    <CharacterSet>Unicode</CharacterSet>\n  </PropertyGroup>\n";
    };
    Cfg("Debug", "Win32", true); Cfg("Release", "Win32", false);
    Cfg("Debug", "x64", true); Cfg("Release", "x64", false);
    o << "  <Import Project=\"$(VCTargetsPath)\\Microsoft.Cpp.props\" />\n";
    auto Link = [&](const char* cfg, const char* plat, const char* outdir) {
        o << "  <ItemDefinitionGroup Condition=\"'$(Configuration)|$(Platform)'=='" << cfg << "|" << plat << "'\">\n";
        o << "    <ClCompile>\n      <WarningLevel>Level3</WarningLevel>\n      <LanguageStandard>stdcpp17</LanguageStandard>\n";
        if (sdk)
            o << "      <AdditionalIncludeDirectories>$(ImGuiSdkRoot)\\include;$(ImGuiSdkRoot)\\include\\backends;%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories>\n";
        o << "      <PreprocessorDefinitions>WIN32_LEAN_AND_MEAN;_CRT_SECURE_NO_WARNINGS;%(PreprocessorDefinitions)</PreprocessorDefinitions>\n    </ClCompile>\n";
        o << "    <Link>\n      <SubSystem>Windows</SubSystem>\n";
        if (sdk)
            o << "      <AdditionalLibraryDirectories>$(ImGuiSdkRoot)\\lib;%(AdditionalLibraryDirectories)</AdditionalLibraryDirectories>\n";
        o << "      <AdditionalDependencies>" << (dll ? DllBackendLibsVcx() : BackendLibsVcx()) << ";%(AdditionalDependencies)</AdditionalDependencies>\n    </Link>\n";
        if (sdk) {
            // v7: fonts klasorunu ciktiya tasi (Turkce glifler calisma aninda da hazir)
            o << "    <PostBuildEvent>\n      <Command>xcopy /E /I /Y \"$(ProjectDir)fonts\" \"$(OutDir)fonts\" 2&gt;nul\nexit 0</Command>\n    </PostBuildEvent>\n";
        } else {
            o << "    <PostBuildEvent>\n      <Command>xcopy /E /I /Y \"$(ProjectDir)imgui\" \"$(OutDir)imgui\" 2&gt;nul\nxcopy /E /I /Y \"$(ProjectDir)fonts\" \"$(OutDir)fonts\" 2&gt;nul\nexit 0</Command>\n    </PostBuildEvent>\n";
        }
        o << "  </ItemDefinitionGroup>\n";
    };
    Link("Debug", "Win32", "Debug"); Link("Release", "Win32", "Release");
    Link("Debug", "x64", "Debug"); Link("Release", "x64", "Release");
    // kaynaklar
    o << "  <ItemGroup>\n";
    o << "    <ClCompile Include=\"" << (dll ? "dllmain.cpp" : "main.cpp") << "\" />\n";
    for (auto& f : forms::All()) o << "    <ClCompile Include=\"" << f.name << ".cpp\" />\n";
    // v8.4: DLL üretimi backend cpp'si SEÇİLİ motordan (dx8 → YOK: özel çizer
    // dllmain.cpp içinde; boş ClCompile satırı üretilmez)
    std::string dllImpl = DllBackendImpl();
    if (sdk) {
        // v7: SDK kaynaklari %APPDATA%\imgui_sdk'dan DERLENIR (projeye kopya yok)
        o << "    <ClCompile Include=\"$(ImGuiSdkRoot)\\src\\imgui.cpp\" />\n";
        o << "    <ClCompile Include=\"$(ImGuiSdkRoot)\\src\\imgui_draw.cpp\" />\n";
        o << "    <ClCompile Include=\"$(ImGuiSdkRoot)\\src\\imgui_tables.cpp\" />\n";
        o << "    <ClCompile Include=\"$(ImGuiSdkRoot)\\src\\imgui_widgets.cpp\" />\n";
        if (!(dll && dllImpl.empty()))
            o << "    <ClCompile Include=\"$(ImGuiSdkRoot)\\src\\backends\\" << (dll ? dllImpl : BackendImpl()) << "\" />\n";
        o << "    <ClCompile Include=\"$(ImGuiSdkRoot)\\src\\backends\\imgui_impl_win32.cpp\" />\n";
    } else {
        o << "    <ClCompile Include=\"imgui\\imgui.cpp\" />\n";
        o << "    <ClCompile Include=\"imgui\\imgui_draw.cpp\" />\n";
        o << "    <ClCompile Include=\"imgui\\imgui_tables.cpp\" />\n";
        o << "    <ClCompile Include=\"imgui\\imgui_widgets.cpp\" />\n";
        o << "    <ClCompile Include=\"imgui\\imgui_demo.cpp\" />\n";
        if (!(dll && dllImpl.empty()))
            o << "    <ClCompile Include=\"imgui\\backends\\" << (dll ? dllImpl : BackendImpl()) << "\" />\n";
        o << "    <ClCompile Include=\"imgui\\backends\\imgui_impl_win32.cpp\" />\n";
    }
    o << "  </ItemGroup>\n";
    o << "  <ItemGroup>\n";
    auto Hdr = [&](const char* n) { o << "    <ClInclude Include=\"" << n << "\" />\n"; };
    Hdr("Global.h");
    for (auto& f : forms::All()) Hdr((f.name + ".h").c_str());
    if (!sdk) { Hdr("imgui\\imgui.h"); Hdr("imgui\\imconfig.h"); Hdr("imgui\\imgui_internal.h"); }
    o << "  </ItemGroup>\n";
    o << "  <Import Project=\"$(VCTargetsPath)\\Microsoft.Cpp.targets\" />\n</Project>\n";
    return o.str();
}

// ---------------------------------------------------------------------------
//  v7: .vcxproj.filters - VS Cozum Gezgini filtre agaci
//  (Kaynak Dosyalar / Baslik Dosyalar / ImGui SDK - %APPDATA%\imgui_sdk)
std::string EmitVcxprojFilters(const std::string& pn) {
    (void)pn;
    bool sdk = g_settings.useSdk && !SdkRootNow().empty();
    bool dll = forms::ProjectDll();   // v7.7
    std::string dllImpl = DllBackendImpl();   // v8.4 (dx8 → boş: satır yok)
    std::ostringstream o;
    o << "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n";
    o << "<Project ToolsVersion=\"4.0\" xmlns=\"http://schemas.microsoft.com/developer/msbuild/2003\">\n";
    o << "  <ItemGroup>\n    <Filter Include=\"Kaynak Dosyalar\">\n      <UniqueIdentifier>{4FC737F1-C7A5-4376-A066-2A32D752A2FF}</UniqueIdentifier>\n    </Filter>\n";
    o << "    <Filter Include=\"Baslik Dosyalar\">\n      <UniqueIdentifier>{93995380-89BD-4b04-88EB-625FBE52EBFB}</UniqueIdentifier>\n    </Filter>\n";
    o << "    <Filter Include=\"ImGui SDK\">\n      <UniqueIdentifier>{8d5a1d4e-6f7b-4c8a-9a2b-3c5d6e7f8a9b}</UniqueIdentifier>\n    </Filter>\n  </ItemGroup>\n";
    o << "  <ItemGroup>\n";
    auto CC = [&](const std::string& f, const char* filt) {
        o << "    <ClCompile Include=\"" << f << "\">\n      <Filter>" << filt << "</Filter>\n    </ClCompile>\n";
    };
    CC(dll ? "dllmain.cpp" : "main.cpp", "Kaynak Dosyalar");
    for (auto& f : forms::All()) CC(f.name + ".cpp", "Kaynak Dosyalar");
    if (sdk) {
        CC("$(ImGuiSdkRoot)\\src\\imgui.cpp", "ImGui SDK");
        CC("$(ImGuiSdkRoot)\\src\\imgui_draw.cpp", "ImGui SDK");
        CC("$(ImGuiSdkRoot)\\src\\imgui_tables.cpp", "ImGui SDK");
        CC("$(ImGuiSdkRoot)\\src\\imgui_widgets.cpp", "ImGui SDK");
        if (!(dll && dllImpl.empty()))
            CC("$(ImGuiSdkRoot)\\src\\backends\\" + std::string(dll ? dllImpl : BackendImpl()), "ImGui SDK");
        CC("$(ImGuiSdkRoot)\\src\\backends\\imgui_impl_win32.cpp", "ImGui SDK");
    } else {
        CC("imgui\\imgui.cpp", "ImGui SDK");
        CC("imgui\\imgui_draw.cpp", "ImGui SDK");
        CC("imgui\\imgui_tables.cpp", "ImGui SDK");
        CC("imgui\\imgui_widgets.cpp", "ImGui SDK");
        CC("imgui\\imgui_demo.cpp", "ImGui SDK");
        if (!(dll && dllImpl.empty()))
            CC("imgui\\backends\\" + std::string(dll ? dllImpl : BackendImpl()), "ImGui SDK");
        CC("imgui\\backends\\imgui_impl_win32.cpp", "ImGui SDK");
    }
    o << "  </ItemGroup>\n";
    o << "  <ItemGroup>\n";
    auto HH = [&](const std::string& f) {
        o << "    <ClInclude Include=\"" << f << "\">\n      <Filter>Baslik Dosyalar</Filter>\n    </ClInclude>\n";
    };
    HH("Global.h");
    for (auto& f : forms::All()) HH(f.name + ".h");
    o << "  </ItemGroup>\n";
    o << "</Project>\n";
    return o.str();
}

std::string EmitMingwScript(const std::string& pn) {
    bool sdk = g_settings.useSdk && !SdkRootNow().empty();
    bool dll = forms::ProjectDll();   // v8.4: DLL → -shared (dllmain.cpp, seçili DX)
    const char* backendFlag = "-ld3d11 -ldxgi -ld3dcompiler";
    std::string implFile = "imgui_impl_dx11.cpp";
    // v7.4: imgui_impl_win32.cpp HER backend'le derlenir → -ldwmapi hepsinde
    // (dx12 "DwmEnableBlurBehindWindow tanımsız" bağlama hatası böylece giderildi)
    switch ((EditorBackend)g_settings.backend) {
    case EditorBackend::DX9: backendFlag = "-ld3d9 -ld3dcompiler -ldwmapi"; implFile = "imgui_impl_dx9.cpp"; break;
    case EditorBackend::DX10: backendFlag = "-ld3d10 -ld3dcompiler -ldxgi -ldwmapi"; implFile = "imgui_impl_dx10.cpp"; break;
    case EditorBackend::DX11: backendFlag = "-ld3d11 -ldxgi -ld3dcompiler -ldwmapi"; implFile = "imgui_impl_dx11.cpp"; break;
    case EditorBackend::DX12: backendFlag = "-ld3d12 -ldxgi -ld3dcompiler -ldwmapi"; implFile = "imgui_impl_dx12.cpp"; break;
    case EditorBackend::OPENGL3: backendFlag = "-lopengl32 -ldwmapi"; implFile = "imgui_impl_opengl3.cpp"; break;
    }
    if (dll) {
        // v8.4: DLL üretimi SEÇİLİ DX'i kullanır ("hep DX11" kısıtı kalktı;
        // dx8 = dinamik d3d8.dll — import kütüphanesi/backend cpp YOK)
        switch ((EditorBackend)ProdBackend()) {
        case EditorBackend::DX9:  backendFlag = "-ld3d9 -ld3dcompiler -ldwmapi";  implFile = "imgui_impl_dx9.cpp";  break;
        case EditorBackend::DX10: backendFlag = "-ld3d10 -ld3dcompiler -ldxgi -ldwmapi"; implFile = "imgui_impl_dx10.cpp"; break;
        case EditorBackend::DX11: backendFlag = "-ld3d11 -ldxgi -ld3dcompiler -ldwmapi"; implFile = "imgui_impl_dx11.cpp"; break;
        case EditorBackend::DX12: backendFlag = "-ld3d12 -ldxgi -ld3dcompiler -ldwmapi"; implFile = "imgui_impl_dx12.cpp"; break;
        case EditorBackend::OPENGL3: backendFlag = "-lopengl32 -ldwmapi"; implFile = "imgui_impl_opengl3.cpp"; break;
        case EditorBackend::DX8:  backendFlag = "-ldwmapi"; implFile = ""; break;
        }
    }
    std::ostringstream o;
    o << "#!/bin/bash\n# IMGUI_GOD_SSSTIER uretimi - MinGW/GCC/clang bagimsiz derleme (x64)\n";
    if (sdk) o << "# v7: ImGui SDK %APPDATA%\\imgui_sdk'dan derlenir (projeye kopya yok)\n";
    o << "set -e\ncd \"$(dirname \"$0\")\"\nmkdir -p Bin\n";
    o << "CXX=${CXX:-}\n";
    o << "if [ -z \"$CXX\" ]; then\n";
    o << "  for c in x86_64-w64-mingw32-clang++ x86_64-w64-mingw32-g++-posix x86_64-w64-mingw32-g++ i686-w64-mingw32-g++; do\n";
    o << "    command -v \"$c\" >/dev/null 2>&1 && CXX=\"$c\" && break\n";
    o << "  done\n";
    o << "fi\n";
    o << "[ -n \"$CXX\" ] || { echo 'MinGW derleyicisi bulunamadi (x86_64-w64-mingw32-g++)'; exit 1; }\n";
    if (sdk) {
        // SDK yolu: $IMGOD_SDK ya da APPDATA (MSYS/Git-Bash'te C:\...\ → C:/.../)
        o << "SDK=\"${IMGOD_SDK:-}\"\n";
        o << "[ -n \"$SDK\" ] || SDK=\"${APPDATA//\\\\//}/imgui_sdk\"\n";
        o << "[ -f \"$SDK/src/imgui.cpp\" ] || { echo \"ImGui SDK yok: $SDK (imgui_sdk.zip'i %APPDATA%'ya cikartin)\"; exit 1; }\n";
        o << "SRCS=\"" << (dll ? "dllmain.cpp" : "main.cpp");
        for (auto& f : forms::All()) o << " " << f.name << ".cpp";
        o << " $SDK/src/imgui.cpp $SDK/src/imgui_draw.cpp $SDK/src/imgui_tables.cpp $SDK/src/imgui_widgets.cpp";
        if (implFile.empty())
            o << " $SDK/src/backends/imgui_impl_win32.cpp\"\n";
        else
            o << " $SDK/src/backends/" << implFile << " $SDK/src/backends/imgui_impl_win32.cpp\"\n";
        if (dll)
            o << "\"$CXX\" -O2 -std=c++17 -shared -static -o Bin/" << pn << ".dll $SRCS "
              << " -I. -I\"$SDK/include\" -I\"$SDK/include/backends\" " << backendFlag
              << " -luuid -lole32 -lgdi32 -lwinmm -limm32\n";
        else
            o << "\"$CXX\" -O2 -std=c++17 -municode -mwindows -static -o Bin/" << pn << ".exe $SRCS "
              << " -I. -I\"$SDK/include\" -I\"$SDK/include/backends\" " << backendFlag
              << " -luuid -lole32 -lgdi32 -lwinmm -limm32\n";
    } else {
        o << "SRCS=\"" << (dll ? "dllmain.cpp" : "main.cpp");
        for (auto& f : forms::All()) o << " " << f.name << ".cpp";
        o << " imgui/imgui.cpp imgui/imgui_draw.cpp imgui/imgui_tables.cpp imgui/imgui_widgets.cpp";
        if (implFile.empty())
            o << " imgui/backends/imgui_impl_win32.cpp\"\n";
        else
            o << " imgui/backends/" << implFile << " imgui/backends/imgui_impl_win32.cpp\"\n";
        if (dll)
            o << "\"$CXX\" -O2 -std=c++17 -shared -static -o Bin/" << pn << ".dll $SRCS "
              << " -I. -Iimgui -Iimgui/backends " << backendFlag
              << " -luuid -lole32 -lgdi32 -lwinmm -limm32\n";
        else
            o << "\"$CXX\" -O2 -std=c++17 -municode -mwindows -static -o Bin/" << pn << ".exe $SRCS "
              << " -I. -Iimgui -Iimgui/backends " << backendFlag
              << " -luuid -lole32 -lgdi32 -lwinmm -limm32\n";
    }
    o << "echo OK: Bin/" << pn << (dll ? ".dll" : ".exe") << "\n";
    return o.str();
}

// ---------------------------------------------------------------------------
//  ImGui SDK kopyalama (exe yanındaki imgui/ klasöründen)
bool CopyImGuiSdk(const std::string& destRoot) {
    // ImGui SDK konumu: exe yanı VEYA exe'nin üst klasörlerinde (Bin/.. gibi)
    std::string src;
    {
        std::vector<std::string> roots{ g_exeDirA };
        for (int up = 0; up < 4; up++) {
            size_t slash = roots.back().find_last_of("/\\");
            if (slash == std::string::npos) break;
            roots.push_back(roots.back().substr(0, slash));
        }
        roots.push_back(".");
        for (auto& r : roots) {
            std::string cand = JoinPathA(r, g_settings.imguiDir);
            if (FileExistsA(cand)) { src = cand; break; }
        }
    }
    if (src.empty()) return false;
    std::string dst = JoinPathA(destRoot, "imgui");
    if (!MkDirsA(dst) || !MkDirsA(JoinPathA(dst, "backends"))) return false;
    // kaynak backends düzeni: SDK (imgui/backends/) VEYA düz (editör imgui/ sınıfsız)
    std::string srcBack = JoinPathA(src, "backends");
    if (!FileExistsA(srcBack)) srcBack = src;
    const char* core[] = {
        "imgui.h", "imgui.cpp", "imgui_draw.cpp", "imgui_tables.cpp", "imgui_widgets.cpp", "imgui_demo.cpp",
        "imgui_internal.h", "imconfig.h", "imstb_rectpack.h", "imstb_textedit.h", "imstb_truetype.h", "LICENSE.txt",
    };
    for (const char* f : core) {
        std::string s = JoinPathA(src, f), d = JoinPathA(dst, f);
        std::string data;
        if (ReadFileTextA(s, data) && !WriteFileTextA(d, data)) return false;
    }
    // backend dosyaları: seçilen backend + win32 (+ opengl3 için loader başlığı)
    std::vector<std::string> be{ "imgui_impl_win32.cpp" };   // v8.4: win32 her zaman
    if (!BackendImpl().empty()) be.push_back(BackendImpl()); // seçili motor (dx8 → yok)
    for (auto& b : be) {
        std::string data;
        if (!ReadFileTextA(JoinPathA(srcBack, b), data)) return false;
        if (!WriteFileTextA(JoinPathA(JoinPathA(dst, "backends"), b), data)) return false;
        // eş .h dosyası
        std::string h = b.substr(0, b.size() - 4) + ".h";
        if (ReadFileTextA(JoinPathA(srcBack, h), data))
            WriteFileTextA(JoinPathA(JoinPathA(dst, "backends"), h), data);
    }
    if (g_settings.backend == (int)EditorBackend::OPENGL3) {
        std::string data;
        if (ReadFileTextA(JoinPathA(srcBack, "imgui_impl_opengl3_loader.h"), data))
            WriteFileTextA(JoinPathA(JoinPathA(dst, "backends"), "imgui_impl_opengl3_loader.h"), data);
    }
    return true;
}

// ---------------------------------------------------------------------------
//  TAM PROJE YAYINI
bool EmitProject(const std::string& folder) {
    forms::ParkActiveToModel();   // g_model → aktif form girdisi (üretim güncel veriyle)
    if (!MkDirsA(folder)) return false;
    std::string pn = g_settings.projectName;
    // klasör yapısı (v7.2): <folder>/<pn>/ İÇİNDE her şey — kaynaklar + .sln
    // (kullanıcı: "sln imgui demo nun içinde olmalı" — eski sürümlerde .sln
    // klasörün DIŞINDA üretiliyordu)
    std::string projDir = JoinPathA(folder, pn);
    std::string binDir = JoinPathA(projDir, "Bin");
    if (!MkDirsA(projDir) || !MkDirsA(binDir)) return false;

    // ImGui SDK kopyası — v7 SDK modunda GEREK YOK (include/lib %APPDATA%\imgui_sdk'den)
    if (!g_settings.useSdk || SdkRootNow().empty()) {
        if (!CopyImGuiSdk(projDir)) return false;
    }
    // v7: tasarımı da projeye göm — "Projelerim"den geri açılabilsin
    forms::SaveFolderProject(projDir);
    // fonts/ kopyala (DejaVu — Türkçe karakter desteği; editör exe yanı/üstlerinden)
    {
        const char* cand[] = { "fonts/DejaVuSans.ttf", "fonts\\DejaVuSans.ttf" };
        std::string srcFont;
        // exe yanında ve üstlerinde ara
        std::vector<std::string> roots{ g_exeDirA };
        for (int up = 0; up < 3; up++) {
            std::string r = roots.back();
            size_t slash = r.find_last_of("/\\");
            if (slash == std::string::npos) break;
            roots.push_back(r.substr(0, slash));
        }
        roots.push_back(".");
        for (auto& r : roots) {
            std::string f = JoinPathA(r, "fonts/DejaVuSans.ttf");
            std::string data;
            // v7: köke çökmüş roots[""] geçerli — "." olarak yorumla (cwd)
            if (ReadFileTextA(f, data)) { srcFont = r.empty() ? "." : r; break; }
        }
        if (!srcFont.empty()) {
            std::string dstFonts = JoinPathA(projDir, "fonts");
            MkDirsA(dstFonts);
            const char* names[] = { "DejaVuSans.ttf", "DejaVuSansMono.ttf" };
            for (auto& n2 : names) {
                std::string data;
                if (ReadFileTextA(JoinPathA(srcFont, std::string("fonts/") + n2), data))
                    WriteFileTextA(JoinPathA(dstFonts, n2), data);
            }
        }
    }


    // Global.h — içerik aynıysa dokunma (write-if-different)
    if (!WriteFileIfDifferent(JoinPathA(projDir, "Global.h"), EmitGlobalH())) return false;
    // main.cpp (v7 SDK modu: imgui/backends/... → doğrudan backend başlığı)
    // v7.1 SENKRON: imza (motor+tema+form listesi) DEĞİŞMEDİYSE mevcut dosya
    // korunur — kullanıcının main.cpp'e yazdığı kod kaybolmaz.
    {
        // yeni içerik + ikincil form eklemeleri
        std::string mc = EmitMainCpp();
        if (g_settings.useSdk && !SdkRootNow().empty()) {
            for (size_t p2 = 0; (p2 = mc.find("imgui/backends/imgui_impl_", p2)) != std::string::npos; )
                mc.replace(p2, strlen("imgui/backends/"), "");
        }
        // v7.4: açılış formu ana şablonda ZATEN var (__STARTFORM__) — buraya
        // yalnız DİĞER formlar eklenir; açılış hangi indekste olursa olsun her
        // form TAM BİR KEZ kaydedilir (eski kod hep Form1'i şablon, 1..n'yi
        // ekleme yapıyordu → açılış formu Form2 olunca ÇİFT kayıt olurdu)
        int startIdx = (int)forms::StartupIndex();
        if (startIdx < 0 || startIdx >= (int)forms::Count()) startIdx = 0;
        if (forms::Count() > 1) {
            std::string incs, decls, regs, firstOther;
            for (size_t i = 0; i < forms::Count(); i++) {
                if ((int)i == startIdx) continue;          // açılış formu şablonda
                auto& f = *forms::At(i);
                if (firstOther.empty()) firstOther = f.name;
                std::string ttl = f.name;
                auto tit = f.model.formProps.find("Text");
                if (tit != f.model.formProps.end() && !tit->second.empty()) ttl = tit->second;
                int fw2 = f.model.formW > 0 ? f.model.formW : 430;
                int fh2 = f.model.formH > 0 ? f.model.formH : 460;
                incs += "#include \"" + f.name + ".h\"\n";
                decls += "    " + f.name + " " + LowerFirst(f.name) + ";\n";
                regs += "    " + LowerFirst(f.name) + ".Name = \"" + f.name + "\";   // GotoForm/ShowForm ada göre bulur\n"
                        "    " + LowerFirst(f.name) + ".DesignW = " + std::to_string(fw2) + ";  "
                        + LowerFirst(f.name) + ".DesignH = " + std::to_string(fh2) + ";  "
                        + LowerFirst(f.name) + ".Title = u8\"" + EscCppUtf8(ttl) + "\";   // Panel:VAR — pencere başlığı\n"
                        "    app.Register(&" + LowerFirst(f.name) + ");\n";
            }
            std::string anchorInc = "#include \"" + std::string(forms::At((size_t)startIdx) ? forms::At((size_t)startIdx)->name : "Form1") + ".h\"";
            size_t p = mc.find(anchorInc);
            if (p != std::string::npos) mc.insert(p, incs);
            p = mc.find("    IMOD::App app;");
            if (p != std::string::npos) mc.insert(p + strlen("    IMOD::App app;"), "\n" + decls + regs +
                "    // formlar arası geçiş (herhangi bir olay işleyiciden):\n"
                "    //   IMOD::g_app->GotoForm(\"" + firstOther + "\");  // diğerlerini kapatır, " + firstOther + "'yi açar");
        }
        // imza satırı hesapla + başa göm
        std::string sig = "//== IMGOD:MAIN-SIG ";
        sig += "backend=" + std::to_string(g_settings.backend);
        sig += " theme=" + std::to_string(g_settings.themeId);
        sig += " sdk=" + std::string(g_settings.useSdk ? "1" : "0");
        sig += " vs=" + std::to_string(g_settings.vsYear);
        sig += " fw=15";  // v8.8 çerçeve sürümü — alt-tab koruması + yarım-kare kalkanı
                             // düzeltmeleri: (1) çöküş nedeni .txt'ye düşer
                             // (ImguimDemo_debug/_status/_crash.txt) ve injector
                             // gösterir; (2) SEH koruması — sahne çökerse oyun
                             // KURTARILIR (pencere modu); (3) log KİLİDİ (iki
                             // thread kilitsiz FILE*'a yazıyordu = yığın
                             // bozulması); (4) yıkım sıralaması (ScWaitBusy);
                             // (5) HAZIR OFSET TABLOSU KALDIRILDI — cihaz
                             // "exe-desen" bulucuyla OTOMATİK bulunur
                             // (CreateDevice ppDevice arg — GfxApiFinder v1.4).
                             // fw farklıysa ana dosya yenilenir.
                             // v8.5 (alt sınıf
                             // YOK: girdi mt2hook tarzı GetAsyncKeyState + raw-input
                             // tekerlek; probe default KAPALI — IMOD_SCENE_PROBE=1;
                             // Get* hr-kontrollü geri koyma; DrawUP parçalı) +
                             // v8.4 (DLL backend başlı + mega klasörleri). fw farklıysa
                             // ana dosya yenilenir (eski projeler otomatik alır).

        
        sig += " panel=" + std::string(forms::PanelApp() ? "1" : "0");
        sig += " scene=" + std::string((forms::ProjectDll() && forms::PanelScene()) ? "1" : "0");   // v8.0
        sig += " kind=" + std::string(forms::ProjectDll() ? "dll" : "exe");   // v7.7
        sig += " startup=" + std::string(forms::At((size_t)startIdx) ? forms::At((size_t)startIdx)->name : "Form1");
        sig += " forms=";
        for (size_t i = 0; i < forms::Count(); i++)
            sig += (i ? "," : "") + forms::At(i)->name;
        // v7.4: form BOYUTLARI da imzada — boyut değişince main.cpp yenilensin
        // (appRect = açılış formunun tasarım boyutu; DesignW/H atamaları).
        // "960x696 yaptım ama pencere eski boyutta açılıyor" kalıntısı olmasın.
        sig += " sizes=";
        for (size_t i = 0; i < forms::Count(); i++) {
            auto* fe = forms::At(i);
            sig += (i ? "," : "") + std::to_string(fe->model.formW) + "x" + std::to_string(fe->model.formH);
        }
        // açılış formunun BAŞLIĞI da imzada (Panel:VAR'da pencere başlığıdır)
        {
            auto* sf2 = forms::At((size_t)startIdx);
            std::string ttl = sf2 ? sf2->name : "Form1";
            if (sf2) {
                auto tit = sf2->model.formProps.find("Text");
                if (tit != sf2->model.formProps.end() && !tit->second.empty()) ttl = tit->second;
            }
            for (auto& ch : ttl) if ((unsigned char)ch < 0x20) ch = ' ';
            sig += " title=" + ttl;
        }
        // v7.7: "Proje: DLL" → ana dosya dllmain.cpp (EXE → main.cpp)
        bool dll = forms::ProjectDll();
        std::string mainPath = JoinPathA(projDir, dll ? "dllmain.cpp" : "main.cpp");
        std::string old;
        bool keep = false;
        if (ReadFileTextA(mainPath, old)) {
            size_t sp = old.find("//== IMGOD:MAIN-SIG ");
            if (sp != std::string::npos) {
                size_t e = old.find('\n', sp);
                std::string oldSig = old.substr(sp, e == std::string::npos ? std::string::npos : e - sp);
                // eski dosyadaki imza → karşılaştır (satır sonu temizlenmiş)
                std::string cleanOld = oldSig;
                while (!cleanOld.empty() && (cleanOld.back() == '\r' || cleanOld.back() == ' ')) cleanOld.pop_back();
                keep = (cleanOld == sig);
            }
        }
        if (!keep) {
            mc = sig + "\n" + mc;
            if (!WriteFileTextA(mainPath, mc)) return false;
        }
        // v7.7: EXE↔DLL geçişinde karşıt türün eski dosyası projede kalmasın
        {
            std::string stale = JoinPathA(projDir, dll ? "main.cpp" : "dllmain.cpp");
            if (FileExistsA(stale)) remove(stale.c_str());
        }
    }
    // formlar — v7.1: eski .cpp'deki işleyici gövdeleri KORUNARAK yeniden üretilir
    for (auto& f : forms::All()) {
        std::string cppPath = JoinPathA(projDir, f.name + ".cpp");
        PrevCode prev;
        {
            std::string old;
            if (ReadFileTextA(cppPath, old)) ExtractPrevCode(old, prev);
        }
        if (!WriteFileIfDifferent(cppPath, EmitFormCpp(f.name, f.model, prev.loaded ? &prev : nullptr))) return false;
        if (!WriteFileIfDifferent(JoinPathA(projDir, f.name + ".h"),
                                  EmitFormH(f.name, f.model, prev.loaded ? &prev : nullptr))) return false;
    }
    // .sln + .vcxproj + .filters (v7) — write-if-different
    if (g_settings.genVS2019) {
        // v7.2: .sln PROJE KLASÖRÜNÜN İÇİNDE
        if (!WriteFileIfDifferent(JoinPathA(projDir, pn + ".sln"), EmitSln(pn))) return false;
        if (!WriteFileIfDifferent(JoinPathA(projDir, pn + ".vcxproj"), EmitVcxproj(pn))) return false;
        WriteFileIfDifferent(JoinPathA(projDir, pn + ".vcxproj.filters"), EmitVcxprojFilters(pn));
        // göç: eski düzenin klasör DIŞI .sln'i bizim üretimimizse sil — çözüm
        // tek konumda kalsın ("Documents'ta saçma sapan sln kalıntısı" temizliği)
        {
            std::string legacy = JoinPathA(folder, pn + ".sln");
            if (FileExistsA(legacy)) {
                std::string txt;
                if (ReadFileTextA(legacy, txt) &&
                    txt.find("A1B2C3D4-E5F6-4A5B-8C9D-0E1F2A3B4C5D") != std::string::npos)
                    remove(legacy.c_str());
            }
        }
    }
    // mingw betiği
    if (g_settings.genMinGW) {
        std::string sh = EmitMingwScript(pn);
        WriteFileIfDifferent(JoinPathA(projDir, "build_mingw.sh"), sh);
    }
    // README
    std::string rd = "# " + pn + " — IMGUI_GOD_SSSTIER üretimi\n\n";
    {
        std::ostringstream ro;
        ro << "Derleme:\n  * VS" << g_settings.vsYear << ": " << pn << ".sln aç ("
           << ToolsetOf(g_settings.vsYear) << ", x64/Win32, Unicode)\n";
        if (g_settings.useSdk && !SdkRootNow().empty()) {
            ro << "  * ImGui SDK: %APPDATA%\\imgui_sdk (include + lib + src — projeye kopya yok)\n";
            ro << "    Ayarlar → VC++ Dizinleri otomatik: $(ImGuiSdkRoot)\\include, $(ImGuiSdkRoot)\\lib\n";
        }
        ro << "  * MinGW: bash build_mingw.sh\n\n";
        rd += ro.str();
    }
    rd += "Backend: " + std::string(BackendNameA((EditorBackend)g_settings.backend)) +
          " | Tema: " + theme::NameOf(g_settings.themeId) + "\n";
    rd += "Formlar: ";
    for (auto& f : forms::All()) rd += f.name + " ";
    rd += "\n";
    rd += "SENKRON: editördeki her değişiklik otomatik bu klasöre yazılır (Render blokları\n";
    rd += "güncellenir, işleyici gövdeleriniz korunur). Çift tık = VS'de işleyiciye gider.\n\n";
    // v7.4: açılış formu + panel modu bilgisi
    {
        int sidx = (int)forms::StartupIndex();
        forms::FormEntry* sfm = (sidx >= 0 && sidx < (int)forms::Count()) ? forms::At((size_t)sidx) : nullptr;
        rd += std::string("Açılış formu: ") + (sfm ? sfm->name : "Form1") + "  (editörde form listesinde sağ tık → 'Açılış formu yap')\n";
        // v7.8: DLL'de Panel: VAR = formlar KONAĞIN (oyun) penceresi içinde —
        // dışarı ÇIKAMAZ (ek panel penceresi yok). EXE metni değişmedi.
        rd += std::string("Pencere modu: ");
        if (forms::ProjectDll())
            rd += (forms::ProjectDll() && forms::PanelScene())
                ? "Panel: SCENE (v8.1) — formlar OYUNUN SAHNESINDE çizilir:\n"
                  "             grafik API tespiti (exe importu = kesin kanıt); cihaz BİLİNEN\n"
                  "             exe-desen bulucuyla (CreateDevice ppDevice arg) veya bellek\n"
                  "             taramayla bulunur; doğrulama vtable ADRESİNE değil SLOT\n"
                  "             DEĞERLERİNE + mini probe cihazıyla yapılır (v8.1: Metin2'nin\n"
                  "             heap'e kopyalanmış vtable'ı artık BULUNUR — v8.0'da yanlış\n"
                  "             nesne kancalanıp formlar görünmez oluyordu); EndScene vtable\n"
                  "             kancası kurulur, formlar oyunun KENDİ cihazında çizilir\n"
                  "             (D3D8/D3D9 — Metin2 = D3D8; mt2hook v2.4 tekniğinin ImGui'li\n"
                  "             hali). Kanca 15 sn sessiz kalırsa formlar OTOMATİK pencere\n"
                  "             moduna döner (kayıp form yok).\n"
                  "             F9: sahne <-> bağımsız pencereler; INSERT: gizle/geri aç"
                : forms::PanelApp()
                ? "Panel: VAR — formlar KONAĞIN (oyun) penceresi İÇİNDE yüzer:\n"
                  "             oyun penceresinin DIŞINA ÇIKAMAZ (sürüklerken kenarında durur,\n"
                  "             oyunla birlikte hareket eder); ek panel penceresi YOKTUR (v7.8)"
                : "Panel: YOK — HER FORM kendi çerçevesiz penceresiyle BAĞIMSIZ: konağın\n"
                  "             (oyunun) penceresinin DIŞINA da sürüklenebilir";
        else
            rd += forms::PanelApp()
                ? "Panel: VAR — 'IMOD — Uygulama' paneli içinde yüzen formlar (klasik mod)"
                : "Panel: YOK — HER FORM kendi çerçevesiz penceresiyle masaüstünde: ShowForm YENİ pencere açar,\n"
                  "             başlıktaki küçük X formu TAM kapatır (CloseForm), tümü kapanınca uygulama biter";
        rd += "\n";
        // v7.7: proje türü (EXE/DLL) bilgisi
        if (forms::ProjectDll()) {
            rd += "Proje turu: DLL - ENJEKSIYON modu (v7.7)\n";
            rd += "  * DLL'i bir isleme enjekte et (veya bir program LoadLibrary ile yuklesin)\n";
            rd += "    -> Panel: YOK: formlar KENDI cercevesiz pencereleriyle acilir (bagimsiz -\n";
            rd += "       oyun penceresinin disina da suruklenebilir)\n";
            rd += "    -> Panel: VAR (v7.8): formlar OYUN PENCERESININ ICINDE acilir - disina\n";
            rd += "       CIKAMAZ, oyun penceresiyle birlikte hareket eder (ek panel yok)\n";
            rd += "  * INSERT tusu: menuyu gizle / geri ac (tumu kapaliyken thread bekler;\n";
            rd += "    enjekte edilen islem ASLA kapatilmaz - ExitProcess cagrilamaz)\n";
            rd += "  * F9 tusu (v7.9): Panel VAR <-> YOK calisma aninda gecis —\n";
            rd += "    VAR'da formlar konaktan KOPAR (bagimsiz pencere), YOK'ta konaga\n";
            rd += "    YENIDEN baglanir + icine cekilir (kelepce geri gelir)\n";
            rd += "  * Panel: SCENE (v8.5): lpd3d gibi SAHNE YUKLEME — formlar oyunun\n";
            rd += "    sahesinde cizilir: API tespiti (exe importu = kesin kanit) +\n";
            rd += "    v8.5 COKUS DUZELTMESI: oyun penceresi alt sinifi YOK (girdi\n";
            rd += "    GetAsyncKeyState + raw-input tekerlek), probe default kapali\n";
            rd += "    (IMOD_SCENE_PROBE=1 ile acilir), Get* hr-kontrollu, DrawUP parcasi —\n";
            rd += "    Sahne tespiti (exe importu = kesin kanit) +\n";
            rd += "    cihaz bulma (bilinen yol tablosu + exe-desen tarama; dogrulama\n";
            rd += "    vtable slot DEGERLERIYLE + mini probe cihaziyla — Metin2'nin heap\n";
            rd += "    vtable kopyasi v8.1'de bulunur) + EndScene vtable kancasi (D3D8/\n";
            rd += "    D3D9; Metin2 = D3D8). F9: sahne <-> bagimsiz pencereler. Kanca\n";
            rd += "    15 sn sessiz kalirsa formlar OTOMATIK pencere moduna doner\n";
            rd += "  * ImguimDemo_debug.txt : DLL'IN yanina yazilir — adim adim iz (api tespiti,\n"
                  "    cihaz yolu, kareler, [HB] kalp atisi, F9/bekci olaylari)\n"
                  "  * ImguimDemo_status.txt: canli durum (injector.exe bunu izler)\n"
                  "  * ImguimDemo_crash.txt : COKUS RAPORU — istisna kodu, SUCLU MODUL+ofset,\n"
                  "    erisim turu, yazmaclar, yigin, SON ASAMA (neden coktugu burada yazar)\n"
                  "  * ImguimDemo_crash.dmp : minidump (dbghelp varsa)\n"
                  "  * COKUS KORUMASI (v8.6): MSVC derlemelerinde sahne cokerse oyun\n"
    "    KURTARILIR — kanca iner, formlar pencere moduna gecer, nedeni crash.txt'tedir\n";
            rd += "  * v8.7 KOK-NEDEN DUZELTMESI: UnlockRect ABI — IDirect3DTexture8::\n"
                  "    UnlockRect(Level) this+Level=2 parametredir; v8.6 tek this gonderiyordu\n"
                  "    (MSVC x86'da d3d8.dll icinde cokus + ESP kaymasi; GCC'de sessiz).\n"
                  "    Simdi (tex, 0) gonderilir — font kurulumu ABI-temiz.\n";
            rd += "  * v8.8 ALT-TAB KORUMASI: oyun arka plana gecince (alt-tab/\n"
                  "    kucultme) SAHNE modu artik DUSMEZ — sessizlik normaldir, bekci\n"
                  "    bekler; oyuna donunce cizim kendiliginden surer (F9 gerekmez).\n"
                  "    Pencere moduna otomatik dusus yalniz oyun ON PLANDAYSA ve kanca\n"
                  "    15 sn gercekten sessizse (gercek ariza) yapilir.\n";
            rd += "  * v8.8 YARIM-KARE KALKANI: cokus kare ortasinda yakalanirsa ImGui\n"
                  "    baglami yikilir, yeniden giriste TAZE acilir; kapanmamis kare olsa\n"
                  "    bile giriste EndFrame ile kapatilir — 'Forgot to call Render()/\n"
                  "    EndFrame()' dogrulama kutusu (imgui.cpp:10169) artik IMKANSIZ.\n";
            rd += "    + [HB] kalp atisi + [ES] ilk tetiklenme kaniti)\n";
            rd += "  * Elle kontrol (GetProcAddress): imod_start() / imod_stop() / imod_toggle() / imod_mode()\n";
            rd += "  * fonts/ klasorunu DLL'IN YANINA kopyalayin (fontlar DLL'in klasorunde aranir)\n";
            rd += "  * v8.4: DLL uretimi SECILI DX ile yapilir (dx8/dx9/dx10/dx11/dx12)\n";
            rd += "    dx8 = Metin2 native: ozel D3D8 cizeri (d3d8.dll dinamik) + sahne kancasi\n";
            rd += "    MEGA DERLE her DX'i kendi klasorune cikarir: Release\\dx8\\Ad.dll ... Debug\\dx12\\Ad.dll\n\n";
        } else {
            rd += "Proje turu: EXE - normal uygulama (wWinMain)\n\n";
        }
    }
    rd += "Formlar arası geçiş — herhangi bir olay işleyiciden (API adı v7.4: IMOD):\n";
    rd += "  IMOD::g_app->GotoForm(\"Form2\");   // diğer formları kapatır, Form2'yi açar (geçiş)\n";
    rd += "  IMOD::g_app->ShowForm(\"Form2\");   // Form2'yi açar (diğerleri açık kalır)\n";
    rd += "  IMOD::g_app->HideForm(\"Form1\");   // Form1'i gizler — DURUM HATIRLANIR (TextBox yazısı kalır)\n";
    rd += "  IMOD::g_app->CloseForm(\"Form2\");  // Form2'yi TAM kapatır — tekrar açınca SIFIRLANIR\n";
    rd += "                                      // (TextBox'a yazdığın silinir, OnLoad yeniden çalışır)\n";
    rd += "  (Panel: YOK — form penceresindeki küçük X düğmesi de CloseForm ile AYNI işi yapar)\n\n";
    rd += "Find(\"Form2\") → FormBase* DÖNER (işaretçi/pointer — integer DEĞİL!):\n";
    rd += "  // 1) Formun kendi tipine çevirip kontrollere eriş (asıl kullanım):\n";
    rd += "  Form2* f2 = (Form2*)IMOD::g_app->Find(\"Form2\");\n";
    rd += "  if (f2) {\n";
    rd += "      f2->textBox1.Value = u8\"Form1'den mesaj\";  // Form2'deki TextBox'a yaz\n";
    rd += "      f2->textBox1.InitBuf = false;               // (yazı hemen yansısın)\n";
    rd += "      strcpy(f2->textBox1.Buf, \"...\");           // ya da buffer'ı doğrudan\n";
    rd += "      f2->button1_Click();                        // Form2'nin olayını çağır\n";
    rd += "  }\n";
    rd += "  // 2) Tip dönüşümü yapmadan temel işlemler:\n";
    rd += "  IMOD::FormBase* fb = IMOD::g_app->Find(\"Form2\");\n";
    rd += "  if (fb) { fb->Show(); fb->Hide(); fb->Close(); }\n";
    WriteFileIfDifferent(JoinPathA(projDir, "README.md"), rd);
    return true;
}

} // namespace codegen
