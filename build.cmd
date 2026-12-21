@echo off
rem SPDX-FileCopyrightText: 2026 Jean-Cyril Poiraud <jclgms@gmail.com>
rem SPDX-License-Identifier: GPL-3.0-or-later
setlocal
set "ROOT=%~dp0"
cd /d "%ROOT%"

if defined VCINSTALLDIR goto :have_vc
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
  for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSPATH=%%i"
)
if defined VSPATH call "%VSPATH%\VC\Auxiliary\Build\vcvars64.bat" >nul
if not defined VCINSTALLDIR if exist "C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools\VC\Auxiliary\Build\vcvars64.bat" call "C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if not defined VCINSTALLDIR (
  echo vcvars64.bat introuvable : installez Visual Studio Build Tools avec la charge de travail C++ x64.
  exit /b 1
)
:have_vc

if not exist build mkdir build
if not exist bin mkdir bin

set "CWINRT=%WindowsSdkDir%Include\%WindowsSDKVersion%cppwinrt"

rc /nologo /I src /fo build\SoundIconHider.res src\SoundIconHider.rc
if errorlevel 1 exit /b 1

cl /nologo /c /O2 /MT /TC /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN ^
  third_party\minhook\src\buffer.c ^
  third_party\minhook\src\hook.c ^
  third_party\minhook\src\trampoline.c ^
  third_party\minhook\src\hde\hde64.c ^
  /I"third_party\minhook\src" /I"third_party\minhook\src\hde" /I"third_party\minhook\include" ^
  /Fo:build\
if errorlevel 1 exit /b 1

cl /nologo /O2 /std:c++17 /EHsc /MT /utf-8 /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX ^
  /D_SILENCE_EXPERIMENTAL_COROUTINE_DEPRECATION_WARNINGS ^
  /I"third_party\minhook\include" /I"%CWINRT%" ^
  src\payload\SoundIconHiderPayload.cpp ^
  build\buffer.obj build\hde64.obj build\hook.obj build\trampoline.obj ^
  /Fo:build\SoundIconHiderPayload.obj ^
  /LD /Fe:build\SoundIconHiderPayload.dll ^
  /link /DLL /OUT:build\SoundIconHiderPayload.dll windowsapp.lib user32.lib advapi32.lib ole32.lib
if errorlevel 1 exit /b 1

copy /Y build\SoundIconHiderPayload.dll bin\SoundIconHiderPayload.dll >nul 2>&1
if errorlevel 1 (
  echo ATTENTION : bin\SoundIconHiderPayload.dll est utilise par explorer.
  echo             Le nouveau fichier est enregistre en bin\SoundIconHiderPayload.dll.new
  echo             Fermez la session ou relancez explorer apres "off" puis relancez ce script.
  copy /Y build\SoundIconHiderPayload.dll bin\SoundIconHiderPayload.dll.new >nul
)

cl /nologo /O2 /std:c++17 /EHsc /MT /utf-8 /DUNICODE /D_UNICODE ^
  src\injector\SoundIconHider.cpp build\SoundIconHider.res ^
  /Fo:build\SoundIconHiderCli.obj /Fe:bin\SoundIconHider.exe advapi32.lib user32.lib
if errorlevel 1 exit /b 1

cl /nologo /O2 /std:c++17 /EHsc /MT /utf-8 /DUNICODE /D_UNICODE /DAGENT ^
  src\injector\SoundIconHider.cpp build\SoundIconHider.res ^
  /Fo:build\SoundIconHiderAgent.obj /Fe:bin\SoundIconHiderAgent.exe ^
  /link /SUBSYSTEM:WINDOWS /ENTRY:wWinMainCRTStartup advapi32.lib user32.lib
if errorlevel 1 exit /b 1

cl /nologo /O2 /std:c++17 /EHsc /MT /utf-8 /DUNICODE /D_UNICODE ^
  src\gui\SoundIconHiderGui.cpp build\SoundIconHider.res ^
  /Fo:build\SoundIconHiderGui.obj /Fe:bin\SoundIconHiderGui.exe ^
  /link /SUBSYSTEM:WINDOWS /ENTRY:wWinMainCRTStartup /MANIFEST:EMBED advapi32.lib user32.lib gdi32.lib
if errorlevel 1 exit /b 1

cl /nologo /O2 /std:c++17 /EHsc /MT /utf-8 /DUNICODE /D_UNICODE ^
  tools\test_log_classifier.cpp ^
  /Fo:build\test_log_classifier.obj /Fe:build\test_log_classifier.exe ^
  /link user32.lib
if errorlevel 1 exit /b 1

cl /nologo /O2 /std:c++17 /EHsc /MT /utf-8 /DUNICODE /D_UNICODE ^
  tools\test_log_io.cpp ^
  /Fo:build\test_log_io.obj /Fe:build\test_log_io.exe
if errorlevel 1 exit /b 1

echo Build OK
