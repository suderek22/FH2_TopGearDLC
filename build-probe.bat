@echo off
setlocal
set "VCVARS=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VCVARS%" set "VCVARS=%ProgramFiles(x86)%\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
call "%VCVARS%" >nul
if errorlevel 1 exit /b 1
cd /d "%~dp0"
if not defined TRACKLOADER_PLATFORM_SDK set "TRACKLOADER_PLATFORM_SDK=..\FH2-Mod-Platform-TrackLoader-2.9.0\include"
if not exist "%TRACKLOADER_PLATFORM_SDK%\fh2mod.h" exit /b 1
if not exist bin mkdir bin
rc /nologo /d TRACKLOADER_PLAYER_PROBE /fo bin\track_version_probe.res track_version.rc
if errorlevel 1 exit /b 1
cl /nologo /LD /O2 /EHsc /W4 /DTRACKLOADER_STANDALONE /DTRACKLOADER_PLAYER_PROBE /std:c++17 /utf-8 /I"%TRACKLOADER_PLATFORM_SDK%" TrackLoaderCPS.cpp track_info_overlay.cpp bin\track_version_probe.res /Fo:bin\ /Fe:bin\TrackLoader-probe.dll
exit /b %errorlevel%
