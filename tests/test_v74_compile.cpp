// test_v74_compile.cpp — Panel: VAR + açılış Form2 varyantını üret (derleme kanıtı için)
#include "../src/imgod.h"
#include "../src/sdkint.h"
#include "../src/projmgr.h"
#include "../src/vsint.h"
#include "../src/codegen.h"
#include "../src/forms.h"
#include "../src/model.h"
#include "../src/catalog.h"
#include <cstdio>
#include <cstdlib>

int main() {
    std::string tmp = "/tmp/v74var";
    system(("rm -rf " + tmp).c_str());
    MkDirsA(tmp);
    std::string fakeAppdata = JoinPathA(tmp, "Roaming");
    MkDirsA(fakeAppdata);
    setenv("APPDATA", fakeAppdata.c_str(), 1);

    g_catalog.LoadBuiltin();
    forms::Init();
    projmgr::CreateParams p;
    p.name = "VarProje";
    p.folder = tmp;
    p.vsYear = 2019;
    p.backend = 0;
    p.themeId = 0;
    p.openAfter = false;
    std::string err;
    if (!projmgr::CreateProject(p, &err)) { printf("CreateProject err=%s\n", err.c_str()); return 1; }

    // Form1: 960x696 + Button; Form2: 500x400 + TextBox + Button
    g_model.formW = 960; g_model.formH = 696;
    g_model.formProps["ClientSize"] = "960, 696";
    g_model.Add("Button", 104, 160);
    forms::NewForm("Form2");
    forms::SwitchTo(1);
    g_model.formW = 500; g_model.formH = 400;
    g_model.formProps["ClientSize"] = "500, 400";
    g_model.Add("TextBox", 60, 60);
    g_model.Add("Button", 60, 120);
    forms::SwitchTo(0);

    // v7.5 ayarları: Panel YOK (kendi çerçevesiz penceresi) + açılış Form2 + TextBox'a kullanıcı kodu
    forms::SetPanelApp(false);
    forms::SetStartupForm("Form2");
    g_modelDirty = true;
    std::string st, er;
    if (!projmgr::SyncActiveProject(&st, &er)) { printf("sync err=%s\n", er.c_str()); return 1; }

    // kullanıcı gövdesi: CloseForm + Find + IGOD eski adı (alias kanıtı)
    std::string pd = JoinPathA(tmp, "VarProje");
    std::string f1p = JoinPathA(pd, "Form1.cpp"), cur;
    ReadFileTextA(f1p, cur);
    size_t h = cur.find("void Form1::button1_Click() {");
    size_t e = cur.find("\n}", h);
    std::string body =
        "void Form1::button1_Click() {\n"
        "    IMOD::g_app->GotoForm(\"Form2\");          // yeni ad\n"
        "    IMOD::g_app->CloseForm(\"Form2\");         // tam kapatma (sıfırlanır)\n"
        "    IGOD::g_app->ShowForm(\"Form2\");          // eski ad hala derlenir (alias)\n"
        "    Form2* f2 = (Form2*)IMOD::g_app->Find(\"Form2\");   // Find → pointer\n"
        "    if (f2) {\n"
        "        f2->textBox1.Value = u8\"Form1'den mesaj\";   // TextBox'a yaz\n"
        "        f2->textBox1.InitBuf = false;\n"
        "    }\n"
        "}";
    cur.replace(h, e - h + 2, body);
    WriteFileTextA(f1p, cur);
    // Form2'de geri dönüş + CloseForm
    std::string f2p = JoinPathA(pd, "Form2.cpp"), cur2;
    ReadFileTextA(f2p, cur2);
    size_t h2 = cur2.find("void Form2::button2_Click() {");
    if (h2 != std::string::npos) {
        size_t e2 = cur2.find("\n}", h2);
        cur2.replace(h2, e2 - h2 + 2,
            "void Form2::button2_Click() {\n"
            "    IMOD::g_app->GotoForm(\"Form1\");   // geri dön\n"
            "}");
        WriteFileTextA(f2p, cur2);
    }
    printf("OK: %s\n", pd.c_str());
    return 0;
}
