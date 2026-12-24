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
            ctx.body << "    if (ImGui::SmallButton(" << ULabel(c, "Text", "Buton") << ")) " << HandlerOf(c->name, "Click") << "();\n";
        else
            ctx.body << "    if (ImGui::Button(" << ULabel(c, "Text", "Buton") << ", " << size << ")) " << HandlerOf(c->name, "Click") << "();\n";
        if (c->GetB("Repeat")) ctx.body << "    ImGui::PopButtonRepeat();\n";
        auto it = c->events.find("Hovered");
        if (it != c->events.end() && !it->second.empty())
            ctx.body << "    if (ImGui::IsItemHovered()) " << it->second << "();\n";
        if (!StrOf(c, "Tooltip", "").empty())
            ctx.body << "    if (ImGui::IsItemHovered()) ImGui::SetTooltip(\"%s\", " << UPlain(StrOf(c, "Tooltip", "")) << ");\n";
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
        ctx.body << "    if (" << c->name << ".Draw()) " << HandlerOf(c->name, "Checked") << "();\n";
        ctx.decls << "    IMOD::Checkbox " << c->name << ";   // tasarım: " << StrOf(c, "Text", "") << "\n";
        ctx.resets << "    " << c->name << ".Checked = " << (c->GetB("Checked") ? "true" : "false") << ";   // tasarım değeri\n";
    }
    else if (t == "RadioButton") {
        Bind(ctx, c, "Text = " + ULabel(c, "Text", "Seçim"));
        Bind(ctx, c, std::string("Active = ") + (c->GetB("Active") ? "true" : "false"));
        Bind(ctx, c, "Width = " + std::to_string(c->w > 0 ? c->w : 0));
        Bind(ctx, c, "Height = " + std::to_string(c->h > 0 ? c->h : 0));
        ctx.body << "    ImGui::SetCursorPos(" << pos << ");\n";
        ctx.body << "    if (" << c->name << ".Draw()) " << HandlerOf(c->name, "Click") << "();\n";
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
        ctx.body << "    if (" << c->name << ".Draw()) " << HandlerOf(c->name, defEv) << "();\n";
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
        ctx.body << "    if (" << c->name << ".Draw()) " << HandlerOf(c->name, "SelectionChanged") << "();\n";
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
        ctx.body << "    if (" << c->name << ".Draw()) " << HandlerOf(c->name, "ColorChanged") << "();\n";
        ctx.decls << "    IMOD::ColorEdit4 " << c->name << ";\n";
    }
    else if (t == "ProgressBar") {
        Bind(ctx, c, "Value = " + FNum((float)atof(NumOf(c, "Value", "0.5").c_str())));
        Bind(ctx, c, "Overlay = " + UPlain(StrOf(c, "Overlay", "")));
        Bind(ctx, c, "Size = " + FVec2(c->w ? c->w : (int)strtol(NumOf(c, "Width", "200").c_str(), nullptr, 10),
                                        c->h ? c->h : (int)strtol(NumOf(c, "Height", "18").c_str(), nullptr, 10)));
        ctx.body << "    ImGui::SetCursorPos(" << pos << ");\n";
        ctx.body << "    " << c->name << ".Draw();\n";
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
        ctx.body << "    " << c->name << ".End();   // child dengesi — her zaman\n";
        ctx.decls << "    IMOD::" << t << " " << c->name << ";\n";
    }
    else if (t == "TabBar") {
        Bind(ctx, c, "Text = " + ULabel(c, "Text", "Sekmeler"));   // ## sonekli tabbar kimliği
        // BOYUT UYGULA (W+H): sekmeler W×H child bölgesine çizilir (canvas aynı).
        Bind(ctx, c, "Size = " + FVec2(c->w ? c->w : (int)strtol(NumOf(c, "Width", "400").c_str(), nullptr, 10),
                                        c->h ? c->h : (int)strtol(NumOf(c, "Height", "220").c_str(), nullptr, 10)));
        ctx.body << "    ImGui::SetCursorPos(" << pos << ");\n";
        ctx.body << "    if (" << c->name << ".Begin()) {\n";
        std::string items = StrOf(c, "Items", "Genel|Ayarlar");
        for (auto& s : SplitW(Utf8ToWideStr(items), L'|')) {
            std::string title = WideStrToUtf8(s);
            ctx.body << "    if (ImGui::BeginTabItem(" << UPlain(title) << ")) {\n";
            for (Ctrl* ch : m.ChildrenOf(const_cast<Ctrl*>(c))) {
                std::string owner = ch->Get("TabOwner", "");
                if (owner == title) EmitCtrl(ctx, ch);
            }
            ctx.body << "        ImGui::EndTabItem();\n    }\n";
        }
        ctx.body << "    }\n";
        ctx.body << "    " << c->name << ".End();   // child dengesi — her zaman\n";
        ctx.decls << "    IMOD::TabBar " << c->name << ";\n";
    }
    else if (t == "Popup") {
        Bind(ctx, c, "Text = " + ULabel(c, "Text", "Pencere"));    // modal başlığı + benzersiz kimlik
        ctx.body << "    " << c->name << ".Draw();\n";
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
        for (auto& s : SplitW(Utf8ToWideStr(StrOf(c, "Commands", "")), L'|')) {
            if (cmds.empty()) continue;
            if (!cmds.empty()) cmds += ", ";
            cmds += UPlain(WideStrToUtf8(s));
        }
        Bind(ctx, c, "Menus = { " + menus + " }");
        Bind(ctx, c, "Commands = { " + cmds + " }");
        ctx.body << "    if (" << c->name << ".Draw()) " << HandlerOf(c->name, "MenuClick") << "();\n";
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
        ctx.initlist << "    " << c->name << ".Tick = []{ " << HandlerOf(c->name, "Tick") << "(); };\n";
        ctx.initlist << "    Timers.push_back(&" << c->name << ");\n";
    }
    else if (t == "FontRef") {
        Bind(ctx, c, "Name = " + UPlain(StrOf(c, "Text", "Arial")));
        Bind(ctx, c, "Size = " + FNum((float)atof(NumOf(c, "Size", "18").c_str())));
        Bind(ctx, c, std::string("Bold = ") + (c->GetB("Bold") ? "true" : "false"));
        ctx.decls << "    IMOD::FontRef " << c->name << ";\n";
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
    const bool ownWin = forms::ProjectDll() || !forms::PanelApp();
    if (ownWin) {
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
    bool Draw() {
        ImVec2 sz = Size;
        if (sz.y <= 0.0f)
            sz.y = ImGui::GetTextLineHeightWithSpacing() * (HeightItems + 0.25f) + ImGui::GetStyle().FramePadding.y * 2.0f;
        if (ImGui::BeginListBox(Text.c_str(), sz)) {
            for (int i = 0; i < (int)Items.size(); i++) {
                if (ImGui::Selectable(Items[i].c_str(), i == Selected)) Selected = i;
            }
            ImGui::EndListBox();
        }
        return false;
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
    bool Begin() {
        ImGuiChildFlags cf = Border ? ImGuiChildFlags_Borders : 0;
        return ImGui::BeginChild(Text.c_str(), Size, cf);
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
    bool Begin() {
        if (Rounding >= 0.0f) ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, Rounding);
        ImGuiChildFlags cf = Border ? ImGuiChildFlags_Borders : 0;
        return ImGui::BeginChild(Text.c_str(), Size, cf);
    }
    void End() {
        ImGui::EndChild();
        if (Rounding >= 0.0f) ImGui::PopStyleVar();
    }
};
struct CollapsingHeader {
    std::string Text = "Başlık";  bool DefaultOpen = true;
    float Width = 0;   // >0: başlık bu genişlikte sınırlanır (child-clip — WYSIWYG)
    bool Wrapped = false, WasOpen = false;
    bool Begin() {
        if (Width > 0) {
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
            ImGui::BeginChild((Text + "_hcw").c_str(), ImVec2(Width, 0.0f), ImGuiChildFlags_AutoResizeY);
            Wrapped = true;
        }
        ImGuiTreeNodeFlags fl = DefaultOpen ? ImGuiTreeNodeFlags_DefaultOpen : 0;
        WasOpen = ImGui::CollapsingHeader(Text.c_str(), fl);
        return WasOpen;
    }
    // HER ZAMAN çağrılır (üretim: if (Begin()){çocuklar} End();) — child dengesi
    void End() { if (Wrapped) { ImGui::EndChild(); ImGui::PopStyleVar(); Wrapped = false; } }
};
struct TreeNode {
    std::string Text = "Düğüm";  bool DefaultOpen = false;
    float Width = 0;   // >0: düğüm bu genişlikte sınırlanır (child-clip — WYSIWYG)
    bool Wrapped = false, WasOpen = false;
    bool Begin() {
        if (Width > 0) {
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
            ImGui::BeginChild((Text + "_ncw").c_str(), ImVec2(Width, 0.0f), ImGuiChildFlags_AutoResizeY);
            Wrapped = true;
        }
        ImGuiTreeNodeFlags fl = DefaultOpen ? ImGuiTreeNodeFlags_DefaultOpen : 0;
        WasOpen = ImGui::TreeNodeEx(Text.c_str(), fl);
        return WasOpen;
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
    void Open() { OpenReq = true; }
    void Close() { OpenReq = false; ImGui::CloseCurrentPopup(); }
    bool Begin() {
        if (OpenReq && !ImGui::IsPopupOpen(Text.c_str()))
            ImGui::OpenPopup(Text.c_str());
        OpenReq = false;
        return ImGui::BeginPopupModal(Text.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize);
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
    ImFont* Resolve() {
        ImGuiIO& io = ImGui::GetIO();
        ImFontAtlas* atlas = io.Fonts;
        ImFont* f = atlas ? atlas->AddFontFromFileTTF(Name.c_str(), Size) : nullptr;
        return f;
    }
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
// v7.7 "Proje: DLL" şablonu — dllmain.cpp (DirectX 11, ENJEKSİYON modu).
// Backend seçimi NE olursa olsun DLL hep DX11'dir: kendi cihazı + kendi
// pencereleri olduğu için konağın grafik motorundan bağımsızdır.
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
//   * DLL üretimi hep DirectX 11 kullanır: KENDİ cihazı/pencereleri olduğu
//     için konağın grafik motoru (D3D9/11/12/OpenGL/...) ÖNEMSİZDİR.
// ============================================================================
#include <windows.h>
static HINSTANCE g_hInstDll = nullptr;          // DllMain doldurur
#define IMOD_MODULE ((HMODULE)g_hInstDll)       // fontlar DLL'İN klasöründe aranır
#include "Global.h"
#include "__STARTFORM__.h"
#include "imgui/backends/imgui_impl_win32.h"
#include "imgui/backends/imgui_impl_dx11.h"
#include <d3d11.h>
#include <dxgi.h>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

IMOD::App* IMOD::g_app = nullptr;   // Global.h extern tanımı (file scope)
extern LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

// ---- durum (iş parçacığı güvenli bayraklar) --------------------------------
static volatile LONG g_threadUp = 0;     // render iş parçacığı çalışıyor mu
static volatile LONG g_quit = 0;         // iş parçacığına çıkış sinyali
static volatile LONG g_toggleReq = 0;    // imod_toggle() isteği (thread'de uygulanır)
static volatile LONG g_modeReq = 0;      // v7.9: F9/imod_mode() isteği (thread'de uygulanır)
static volatile LONG g_dllMainDone = 0;  // DllMain bitti mi (loader-kilit güvenli başlangıç)

// ---- paylaşılan D3D11 cihazı (form pencerelerinin takas zincirleri üstünde) --
static ID3D11Device* g_dev = nullptr;
static ID3D11DeviceContext* g_ctx = nullptr;
static bool CreateDevice() {
    // DLL'de KONAK pencere YOK — yalnız cihaz kurulur; takas zincirleri her
    // form penceresi için ayrıca kurulur (HostEnsure).
    D3D_FEATURE_LEVEL fl;
    const D3D_FEATURE_LEVEL fls[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, fls, 2,
                                   D3D11_SDK_VERSION, &g_dev, &fl, &g_ctx);
    if (hr != S_OK)   // yazılım çizimi yedeği (ekran kartı yoksa / uzak masaüstü)
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, fls, 2,
                               D3D11_SDK_VERSION, &g_dev, &fl, &g_ctx);
    return hr == S_OK;
}

// ---- HER FORM KENDİ PENCERESİNDE ("Panel: YOK" mimarisi) --------------------
static const wchar_t* g_wcName = L"IMODDllForm";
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
// v7.8: konak penceresi ÖLDÜĞÜNDE form pencereleri de ölür (sahip cascade) —
// girdiyi temizle; form YAŞAR → HostEnsure yeni konakta pencereyi YENİDEN açar.
static void HostFree(FormHost* h) {
    h->dying = true;                       // WndProc artık ImGui'e dokunmaz
    HostCleanupRTV(*h);
    if (h->swap) { h->swap->Release(); h->swap = nullptr; }
    if (h->ctx) {
        ImGui::SetCurrentContext(h->ctx);
        ImGui_ImplDX11_Shutdown();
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
    if (!g_dev || !g_ctx) return nullptr;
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
    if (!ok || !h->swap) {
        if (h->hwnd) DestroyWindow(h->hwnd);
        h->hwnd = nullptr;
        if (!e) delete h;                   // yeniden kullanılan girdi listede KALIR
        return nullptr;                     // (bir sonraki karede tekrar denenir)
    }
    HostCreateRTV(*h);
    h->ctx = ImGui::CreateContext();
    ImGui::SetCurrentContext(h->ctx);
    IMOD::SetupFonts();                     // fonts/ — DLL'İN yanında (IMOD_MODULE)
    ImGuiIO& hio = ImGui::GetIO(); (void)hio;
    hio.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    hio.IniFilename = nullptr;              // imgui.ini YOK → TASARIM boyutu
    __THEMECALL__
    ImGui_ImplWin32_Init(h->hwnd);
    ImGui_ImplDX11_Init(g_dev, g_ctx);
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
    if (!CreateDevice()) { UnregisterClassW(g_wcName, g_hInstDll); InterlockedExchange(&g_threadUp, 0); return 0; }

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
            g_ownWin = !g_ownWin;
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
            }
        }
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
        app.Frame(dt);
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
            if (hh->form->Visible && hh->hwnd && !IsWindowVisible(hh->hwnd)) ShowWindow(hh->hwnd, SW_SHOW);
            if (!hh->form->Visible && hh->hwnd && IsWindowVisible(hh->hwnd)) ShowWindow(hh->hwnd, SW_HIDE);
            hi++;
        }
    }
    // TEMİZLİK (v7.7 sırası — kapatma çöküşü düzeltmesi): ÖNCE pencereler,
    // SONRA takas zincirleri, EN SON ImGui bağlamları.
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
    IMOD::g_app = nullptr;
    UnregisterClassW(g_wcName, g_hInstDll);
    if (g_ctx) { g_ctx->Release(); g_ctx = nullptr; }
    if (g_dev) { g_dev->Release(); g_dev = nullptr; }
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
        // ENJEKSİYON: DLL yüklenir yüklenmez menü açılır. Ağır iş (D3D11, ImGui)
        // iş parçacığında — g_dllMainDone işareti DllMain çıkışında konur.
        imod_start();
        InterlockedExchange(&g_dllMainDone, 1);
    } else if (reason == DLL_PROCESS_DETACH) {
        InterlockedExchange(&g_quit, 1);   // iş parçacığı temiz çıksın
    }
    return TRUE;
}
)MAINDLL";


static std::string LowerFirst(std::string s) {
    if (!s.empty()) s[0] = (char)tolower((unsigned char)s[0]);
    return s;
}

std::string EmitMainCpp() {
    // v7.7 "Proje: DLL" → dllmain.cpp şablonu (enjeksiyon modu; INSERT aç/kapa;
    // imod_start/stop). v7.8: Panel: YOK → her form BAĞIMSIZ pencerede (konağın
    // penceresinin dışına sürüklenebilir); Panel: VAR → formlar KONAĞIN (oyun)
    // penceresi İÇİNDE hapsolur (ek panel penceresi YOKTUR).
    // EXE → seçili backend şablonu (Panel: VAR/YOK anahtarla).
    std::string s = forms::ProjectDll() ? kMainDll : kBackendMain[g_settings.backend];
    std::string themeCall = theme::GenThemeApiCall(g_settings.themeId);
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
        Put("__OWNWINDOW__", own ? "true" : "false");
        Put("__APPW__", std::to_string(own ? sw : 1280));
        Put("__APPH__", std::to_string(own ? sh : 800));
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
        o << "      <AdditionalDependencies>" << (dll ? "d3d11.lib;dxgi.lib;d3dcompiler.lib" : BackendLibsVcx()) << ";%(AdditionalDependencies)</AdditionalDependencies>\n    </Link>\n";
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
    if (sdk) {
        // v7: SDK kaynaklari %APPDATA%\imgui_sdk'dan DERLENIR (projeye kopya yok)
        o << "    <ClCompile Include=\"$(ImGuiSdkRoot)\\src\\imgui.cpp\" />\n";
        o << "    <ClCompile Include=\"$(ImGuiSdkRoot)\\src\\imgui_draw.cpp\" />\n";
        o << "    <ClCompile Include=\"$(ImGuiSdkRoot)\\src\\imgui_tables.cpp\" />\n";
        o << "    <ClCompile Include=\"$(ImGuiSdkRoot)\\src\\imgui_widgets.cpp\" />\n";
        o << "    <ClCompile Include=\"$(ImGuiSdkRoot)\\src\\backends\\" << (dll ? "imgui_impl_dx11.cpp" : BackendImpl()) << "\" />\n";
        o << "    <ClCompile Include=\"$(ImGuiSdkRoot)\\src\\backends\\imgui_impl_win32.cpp\" />\n";
    } else {
        o << "    <ClCompile Include=\"imgui\\imgui.cpp\" />\n";
        o << "    <ClCompile Include=\"imgui\\imgui_draw.cpp\" />\n";
        o << "    <ClCompile Include=\"imgui\\imgui_tables.cpp\" />\n";
        o << "    <ClCompile Include=\"imgui\\imgui_widgets.cpp\" />\n";
        o << "    <ClCompile Include=\"imgui\\imgui_demo.cpp\" />\n";
        o << "    <ClCompile Include=\"imgui\\backends\\" << (dll ? "imgui_impl_dx11.cpp" : BackendImpl()) << "\" />\n";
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
        CC("$(ImGuiSdkRoot)\\src\\backends\\" + std::string(dll ? "imgui_impl_dx11.cpp" : BackendImpl()), "ImGui SDK");
        CC("$(ImGuiSdkRoot)\\src\\backends\\imgui_impl_win32.cpp", "ImGui SDK");
    } else {
        CC("imgui\\imgui.cpp", "ImGui SDK");
        CC("imgui\\imgui_draw.cpp", "ImGui SDK");
        CC("imgui\\imgui_tables.cpp", "ImGui SDK");
        CC("imgui\\imgui_widgets.cpp", "ImGui SDK");
        CC("imgui\\imgui_demo.cpp", "ImGui SDK");
        CC("imgui\\backends\\" + std::string(dll ? "imgui_impl_dx11.cpp" : BackendImpl()), "ImGui SDK");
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
    bool dll = forms::ProjectDll();   // v7.7: DLL → -shared (dllmain.cpp, hep DX11)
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
    if (dll) { backendFlag = "-ld3d11 -ldxgi -ld3dcompiler -ldwmapi"; implFile = "imgui_impl_dx11.cpp"; }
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
    std::vector<std::string> be{ BackendImpl(), "imgui_impl_win32.cpp" };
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
        sig += " fw=8";   // v7.9 çerçeve sürümü — F9/imod_mode(): Panel VAR/YOK
                             // ÇALIŞMA ANINDA geçiş (yalnız DLL). fw farklıysa ana
                             // dosya yenilenir (eski dllmain.cpp'ler otomatik F9 alır).
        sig += " panel=" + std::string(forms::PanelApp() ? "1" : "0");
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
            rd += forms::PanelApp()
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
            rd += "  * Elle kontrol (GetProcAddress): imod_start() / imod_stop() / imod_toggle() / imod_mode()\n";
            rd += "  * fonts/ klasorunu DLL'IN YANINA kopyalayin (fontlar DLL'in klasorunde aranir)\n";
            rd += "  * DLL uretimi hep DirectX 11 kullanir (kendi cihazi - konagin motoru onemsiz)\n\n";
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
