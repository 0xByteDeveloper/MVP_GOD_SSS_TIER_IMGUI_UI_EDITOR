// ============================================================================
//  make_sdk.cpp — imgui_sdk.zip içeriğini ÜRETİCİNİN KENDİ KODUYLA kurar.
//  Amaç: zip ile editörün otomatik kurulumu BİRBİRİNİN AYNISI olsun.
//  Çalıştır: g++ -std=c++17 -Isrc -o /tmp/make_sdk tests/make_sdk.cpp \
//            src/imgod.cpp src/sdkint.cpp
//    APPDATA=<staging> /tmp/make_sdk <editorImguiDir>
// ============================================================================
#include "../src/imgod.h"
#include "../src/sdkint.h"
#include <cstdio>
#include <cstdlib>

int main(int argc, char** argv) {
    if (argc < 2) { fprintf(stderr, "kullanim: make_sdk <editorImguiKlasoru>\n"); return 1; }
    std::string pkg = argv[1];
    if (!FileExistsA(JoinPathA(pkg, "imgui.h"))) { fprintf(stderr, "imgui.h yok: %s\n", pkg.c_str()); return 1; }

    std::string root = sdkint::SdkRoot();
    if (root.empty()) { fprintf(stderr, "APPDATA yok\n"); return 1; }
    printf("SDK kok: %s\n", root.c_str());

    if (!sdkint::EnsureLayout()) { fprintf(stderr, "klasor kurulamadi\n"); return 1; }
    std::string err;
    int n = sdkint::InstallFromEditor(&err);
    printf("kurulan dosya: %d  (hata: %s)\n", n, err.c_str());
    if (!sdkint::IsInstalled()) { fprintf(stderr, "kurulum TAM degil\n"); return 1; }
    printf("durum: %s\n", sdkint::StatusText().c_str());
    printf("OK: %s\n", root.c_str());
    return 0;
}
