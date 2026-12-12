@echo off
rem See the desktop app's windows without installing it, on Windows (no Codespace needed).
rem Builds rhc_desktop.exe with Visual Studio's compiler (Build Tools 2017 or later, found with
rem vswhere) and runs it with --preview, which draws the dashboard, the Red Wall and Nightfall
rem with sample data into PNGs and exits. It never installs, blocks, touches the hosts file or
rem starts the Guardian, and it runs without admin rights.
rem
rem   rhc-desktop\preview\preview.bat [folder for the PNGs, default rhc-desktop\preview\out\shots]
setlocal
set "HERE=%~dp0"
set "REPO=%~dp0..\.."
set "OUT=%HERE%out"
set "SHOTS=%~1"
if "%SHOTS%"=="" set "SHOTS=%OUT%\shots"

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (echo Visual Studio Build Tools not found & exit /b 1)
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if "%VS%"=="" (echo No Visual Studio install with the C++ tools & exit /b 1)
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1

if not exist "%OUT%" mkdir "%OUT%"
cd /d "%OUT%" || exit /b 1

rem The app's own manifest asks for admin; the preview's runs as the user
powershell -NoProfile -Command "(Get-Content '%REPO%\rhc-desktop\app.manifest') -replace 'requireAdministrator','asInvoker' | Set-Content -Encoding UTF8 preview.manifest" || exit /b 1
> preview.rc echo 101 ICON "%REPO:\=\\%\\rhc-desktop\\rhc_icon.ico"
>> preview.rc echo 1 24 "preview.manifest"
rc /nologo /fo preview.res preview.rc || exit /b 1

if not exist sqlite3.obj cl /nologo /c /O1 /w "%REPO%\rhc-common\src\sqlite3.c" /Fosqlite3.obj || exit /b 1
cl /nologo /c /O2 /std:c++17 /EHsc /utf-8 /W1 /wd4005 /FI"%HERE%msvc_compat.h" /D_CRT_SECURE_NO_WARNINGS ^
  /I"%REPO%\rhc-common" /I"%REPO%\rhc-desktop\src" ^
  "%REPO%\rhc-common\src\StringUtils.cpp" "%REPO%\rhc-common\src\DatabaseManager.cpp" "%REPO%\rhc-common\src\MomentumEngine.cpp" ^
  "%REPO%\rhc-common\src\ShieldRuleEngine.cpp" "%REPO%\rhc-common\src\LeaderboardEngine.cpp" ^
  "%REPO%\rhc-desktop\src\main.cpp" "%REPO%\rhc-desktop\src\InstallerUI.cpp" "%REPO%\rhc-desktop\src\DesktopUtils.cpp" ^
  "%REPO%\rhc-desktop\src\Guardian.cpp" "%REPO%\rhc-desktop\src\DashboardUI.cpp" "%REPO%\rhc-desktop\src\TrayUI.cpp" ^
  "%REPO%\rhc-desktop\src\SystemOverride.cpp" "%REPO%\rhc-desktop\src\TaskSchedulerSetup.cpp" "%REPO%\rhc-desktop\src\NightfallUI.cpp" "%REPO%\rhc-desktop\src\BlockPauses.cpp" ^
  "%REPO%\rhc-desktop\src\CrashReporter.cpp" "%REPO%\rhc-desktop\src\UIAScanner.cpp" "%REPO%\rhc-desktop\src\HostsBlocker.cpp" ^
  "%REPO%\rhc-desktop\src\ui\SmoothButton.cpp" "%REPO%\rhc-desktop\src\ui\FlexEngine.cpp" "%REPO%\rhc-desktop\src\ui\CSSEngine.cpp" ^
  "%REPO%\rhc-desktop\src\ui\Renderer.cpp" "%REPO%\rhc-desktop\src\ui\CustomModal.cpp" "%REPO%\rhc-desktop\src\ui\FlatCombo.cpp" "%REPO%\rhc-desktop\src\ui\Form.cpp" ^
  "%REPO%\rhc-desktop\cloak\SafeModeCloak.cpp" || exit /b 1
link /nologo /SUBSYSTEM:WINDOWS /MANIFEST:NO /OUT:rhc_preview.exe *.obj preview.res ^
  gdi32.lib user32.lib ole32.lib oleaut32.lib winhttp.lib rpcrt4.lib comctl32.lib uuid.lib powrprof.lib ^
  gdiplus.lib dwmapi.lib uxtheme.lib shell32.lib advapi32.lib taskschd.lib comsupp.lib || exit /b 1

rem A GUI app doesn't hold the console, so wait for it to finish writing
start "" /wait rhc_preview.exe --preview "%SHOTS%"
echo Screenshots in %SHOTS%
