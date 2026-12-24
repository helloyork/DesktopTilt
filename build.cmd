@echo off
setlocal
call "D:\Program\VSBuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
cd /d "%~dp0"
if not exist bin mkdir bin
if not exist obj mkdir obj
set F=/nologo /O2 /EHsc /std:c++17 /utf-8 /W3 /MT /DUNICODE /D_UNICODE /DNOMINMAX /Foobj\
if "%1"=="probe" goto probe
if "%1"=="vdprobe" goto vdprobe
cl %F% src\DesktopTilt.cpp /Fe:bin\DesktopTilt.exe /link /SUBSYSTEM:WINDOWS || exit /b 1
if "%1"=="main" exit /b 0
:probe
cl %F% test\probe.cpp /Fe:obj\probe.exe /link /SUBSYSTEM:CONSOLE || exit /b 1
exit /b 0
:vdprobe
cl %F% test\vdprobe.cpp /Fe:obj\vdprobe.exe /link /SUBSYSTEM:CONSOLE || exit /b 1
