@echo off
setlocal
cd /d "%~dp0"
if not exist build\src\app\Release\pixelboy.exe (
  call setup.bat || exit /b 1
)
if not defined QT_DIR set /p QT_DIR=<build\qt_dir.txt
if exist dist rmdir /s /q dist
mkdir dist\pixelboy
copy /y build\src\app\Release\pixelboy.exe dist\pixelboy >nul
copy /y build\Release\pixelboy-cli.exe dist\pixelboy >nul
"%QT_DIR%\bin\windeployqt.exe" --release --no-translations --no-opengl-sw --verbose 0 dist\pixelboy\pixelboy.exe || exit /b 1
copy /y LICENSE dist\pixelboy >nul
copy /y THIRD_PARTY_NOTICES.md dist\pixelboy >nul
copy /y demo\pixelboy-demo.gb dist\pixelboy >nul
echo Portable build ready in dist\pixelboy
