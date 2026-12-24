// ============================================================================
//  sdkint.h — ImGui SDK yöneticisi (%APPDATA%\imgui_sdk)
//  Kullanıcı talebi (v7): "default olarak appdata roaming klasörünü çeksin
//  imgui_sdk klasörü yapsın" — editör ilk açılışta SDK klasör yapısını kurar,
//  kurulu değilse yanındaki SDK'yı otomatik yükler; üretilen projeler
//  include/lib yollarını BURADAN alır (artık her projeye kopya yok).
//
//  SDK yerleşimi (%APPDATA%\imgui_sdk):
//    include\           imgui.h imconfig.h imgui_internal.h imstb_*.h LICENSE.txt
//    include\backends\  imgui_impl_*.h  (win32/dx9/dx10/dx11/dx12/opengl3/
//                       glfw/sdl2/sdl3/vulkan/wgpu/allegro5/glut/... TÜMÜ)
//    src\               imgui.cpp imgui_draw.cpp imgui_tables.cpp
//                       imgui_widgets.cpp imgui_demo.cpp
//    src\backends\      imgui_impl_*.cpp (+ vulkan\ sdlgpu3\ yardımcıları)
//    lib\               imgui.lib (build_imgui_lib.bat ile üretilir; boş başlar)
//    editor\            projects.json (Projelerim geçmişi — projmgr kullanır)
// ============================================================================
#pragma once
#include <string>
#include <vector>

namespace sdkint {

// %APPDATA%\imgui_sdk kökü (utf-8; APPDATA yoksa boş döner)
std::string SdkRoot();

// SDK alt klasörlerini oluştur (include/src/lib/editor + backends).false=erişim yok
bool EnsureLayout();

// SDK tam kurulu mu? (çekirdek başlık + kaynak + win32/dx11 backend'leri)
bool IsInstalled();

// SDK sürümü ("1.91.8"; include\imgui.h'den okunur; bilinmiyorsa boş)
std::string Version();

// Editör exe yanındaki imgui/ klasöründen SDK'yı kur/yenile.
// Yalnız eksik dosyaları yazar (mevcut kullanıcı düzenini bozmaz).
// Dönen: yazılan dosya sayısı (-1: kaynak bulunamadı)
int InstallFromEditor(std::string* err = nullptr);

// lib\build_imgui_lib.bat — VS2019 komut satırıyla imgui.lib üretir
// (cl.exe /c + lib.exe). İsteğe bağlı: projeler kaynak derlemesiyle de çalışır.
bool WriteLibBuildBat();

// SDK kökünü Windows Gezgini'nde açar
bool OpenSdkFolder();

// Kurulum özeti (başlangıç ekranı durum satırı için)
// "kurulu (v1.91.8, 21 backend)" / "eksik" ...
std::string StatusText();

} // namespace sdkint
