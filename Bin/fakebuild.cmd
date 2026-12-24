@echo off
rem fakebuild.cmd — IMOD_FAKE_MSBUILD test kancasi (v8.2 Derleme Merkezi e2e)
rem MSBuild taklidi: IMOD_BUILD_OUT dosyasini yaratir, vcxproj backend isaretini
rem ve MSBuild tarzi ozeti basar, exit 0.
rem NOT: type/findstr TIRNAKLI yol bu wine derlemesinde sessizce basarisiz
rem (v8.4 e2e dersi) — yol ALINTISIZ verilir (test ortaminda bosluk yok).
echo   %IMOD_BUILD_PRJ% -^> %IMOD_BUILD_OUT%
if not "%IMOD_BUILD_OUT%"=="" type nul > "%IMOD_BUILD_OUT%"
if not "%IMOD_BUILD_DIR%"=="" findstr /C:"imgui_impl_" %IMOD_BUILD_DIR%\%IMOD_BUILD_PRJ%.vcxproj 2>nul
echo    0 Uyarilar
echo    0 Hatalar
exit /b 0
