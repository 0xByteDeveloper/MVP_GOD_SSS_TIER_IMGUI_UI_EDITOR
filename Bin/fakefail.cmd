@echo off
rem fakefail.cmd — IMOD_FAKE_MSBUILD test kancasi (BASARISIZ derleme senaryosu)
rem MSBuild taklidi: derleme hatasi basar, cikti YOK, exit 1.
echo   %IMOD_BUILD_PRJ% -^> (hata senaryosu: cikti uretilmez)
echo Main.cpp(42): error C2065: 'x': undeclared identifier
echo    1 Uyarilar
echo    1 Hatalar
exit /b 1
