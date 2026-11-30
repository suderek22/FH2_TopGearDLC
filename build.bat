@echo off
setlocal
set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VCVARS%" set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
call "%VCVARS%" >nul
if errorlevel 1 exit /b 1
cd /d "%~dp0"
if not exist bin mkdir bin
rc /nologo /fo bin\track_version.res track_version.rc
if errorlevel 1 exit /b 1
cl /nologo /LD /O2 /EHsc /W4 /std:c++17 /utf-8 TrackLoaderCPS.cpp bin\track_version.res /Fo:bin\TrackLoaderCPS.obj /Fe:bin\TrackLoaderCPS.dll
if errorlevel 1 exit /b 1
cl /nologo /LD /O2 /EHsc /W4 /DTRACKLOADER_STANDALONE /std:c++17 /utf-8 TrackLoaderCPS.cpp track_info_overlay.cpp bin\track_version.res /Fo:bin\ /Fe:bin\TrackLoader.dll
exit /b %errorlevel%
