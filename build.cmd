@echo off
rem SPDX-FileCopyrightText: 2026 Jean-Cyril Poiraud <jclgms@gmail.com>
rem SPDX-License-Identifier: GPL-3.0-or-later
setlocal
set "ROOT=%~dp0"
cd /d "%ROOT%"

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not defined VCINSTALLDIR (
  if exist "%VSWHERE%" for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do if exist "%%i\VC\Auxiliary\Build\vcvars64.bat" call "%%i\VC\Auxiliary\Build\vcvars64.bat" >nul
  if not defined VCINSTALLDIR if exist "C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools\VC\Auxiliary\Build\vcvars64.bat" call "C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
)
if not defined VCINSTALLDIR (
  echo vcvars64.bat introuvable : installez Visual Studio Build Tools avec la charge de travail C++ x64.
  exit /b 1
)

rem Derniere norme C++ stable supportee par le compilateur detecte.
set "CXXSTD=/std:c++20"
set /a VCTOOLS_NUM=0
for /f "tokens=1,2 delims=." %%a in ("%VCToolsVersion%") do set /a VCTOOLS_NUM=%%a*100+%%b
if %VCTOOLS_NUM% GEQ 1452 (set "CXXSTD=/std:c++23") else if %VCTOOLS_NUM% GEQ 1443 set "CXXSTD=/std:c++23preview"

if not exist build mkdir build
if not exist bin mkdir bin

powershell -NoProfile -ExecutionPolicy Bypass -File tools\version.ps1
if errorlevel 1 exit /b 1

set "CWINRT=%WindowsSdkDir%Include\%WindowsSDKVersion%cppwinrt"

rc /nologo /I src /I src\common /I build /fo build\TraySlim.res src\TraySlim.rc
if errorlevel 1 exit /b 1

cl /nologo /c /O2 /MT /TC /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN ^
  third_party\minhook\src\buffer.c ^
  third_party\minhook\src\hook.c ^
  third_party\minhook\src\trampoline.c ^
  third_party\minhook\src\hde\hde64.c ^
  /I"third_party\minhook\src" /I"third_party\minhook\src\hde" /I"third_party\minhook\include" ^
  /Fo:build\
if errorlevel 1 exit /b 1

rem Le payload depend des en-tetes C++/WinRT du SDK 19041 (coroutines C++17).
cl /nologo /O2 /std:c++17 /EHsc /MT /utf-8 /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX ^
  /D_SILENCE_EXPERIMENTAL_COROUTINE_DEPRECATION_WARNINGS ^
  /I"third_party\minhook\include" /I"%CWINRT%" /I build ^
  src\payload\TraySlimPayload.cpp ^
  build\buffer.obj build\hde64.obj build\hook.obj build\trampoline.obj ^
  /Fo:build\TraySlimPayload.obj ^
  /LD /Fe:build\TraySlimPayload.dll ^
  /link /DLL /OUT:build\TraySlimPayload.dll windowsapp.lib user32.lib advapi32.lib ole32.lib
if errorlevel 1 exit /b 1

copy /Y build\TraySlimPayload.dll bin\TraySlimPayload.dll >nul 2>&1
if errorlevel 1 (
  echo ATTENTION : bin\TraySlimPayload.dll est utilise par explorer.
  echo             Le nouveau fichier est enregistre en bin\TraySlimPayload.dll.new
  echo             Fermez la session ou relancez explorer apres "off" puis relancez ce script.
  copy /Y build\TraySlimPayload.dll bin\TraySlimPayload.dll.new >nul
)

cl /nologo /c /O2 %CXXSTD% /EHsc /MT /utf-8 /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX ^
  src\common\UpdateCheck.cpp /Fo:build\UpdateCheck.obj
if errorlevel 1 exit /b 1

cl /nologo /O2 %CXXSTD% /EHsc /MT /utf-8 /DUNICODE /D_UNICODE ^
  /I build src\injector\TraySlim.cpp build\TraySlim.res build\UpdateCheck.obj ^
  /Fo:build\TraySlimCli.obj /Fe:bin\TraySlim.exe ^
  /link advapi32.lib user32.lib winhttp.lib
if errorlevel 1 exit /b 1

cl /nologo /O2 %CXXSTD% /EHsc /MT /utf-8 /DUNICODE /D_UNICODE /DAGENT ^
  /I build src\injector\TraySlim.cpp build\TraySlim.res ^
  /Fo:build\TraySlimAgent.obj /Fe:bin\TraySlimAgent.exe ^
  /link /SUBSYSTEM:WINDOWS /ENTRY:wWinMainCRTStartup advapi32.lib user32.lib
if errorlevel 1 exit /b 1

cl /nologo /O2 %CXXSTD% /EHsc /MT /utf-8 /DUNICODE /D_UNICODE ^
  /I build src\gui\TraySlimGui.cpp build\TraySlim.res build\UpdateCheck.obj ^
  /Fo:build\TraySlimGui.obj /Fe:bin\TraySlimGui.exe ^
  /link /SUBSYSTEM:WINDOWS /ENTRY:wWinMainCRTStartup /MANIFEST:EMBED advapi32.lib user32.lib gdi32.lib winhttp.lib
if errorlevel 1 exit /b 1

cl /nologo /O2 %CXXSTD% /EHsc /MT /utf-8 /DUNICODE /D_UNICODE ^
  tools\test_log_classifier.cpp ^
  /Fo:build\test_log_classifier.obj /Fe:build\test_log_classifier.exe ^
  /link user32.lib
if errorlevel 1 exit /b 1

cl /nologo /O2 %CXXSTD% /EHsc /MT /utf-8 /DUNICODE /D_UNICODE ^
  tools\test_log_io.cpp ^
  /Fo:build\test_log_io.obj /Fe:build\test_log_io.exe
if errorlevel 1 exit /b 1

cl /nologo /O2 %CXXSTD% /EHsc /MT /utf-8 /DUNICODE /D_UNICODE ^
  tools\test_update_check.cpp src\common\UpdateCheck.cpp ^
  /Fo:build\ /Fe:build\test_update_check.exe ^
  /link winhttp.lib
if errorlevel 1 exit /b 1

cl /nologo /O2 %CXXSTD% /EHsc /MT /utf-8 /DUNICODE /D_UNICODE ^
  tools\test_agent_policy.cpp ^
  /Fo:build\test_agent_policy.obj /Fe:build\test_agent_policy.exe
if errorlevel 1 exit /b 1

echo Build OK
