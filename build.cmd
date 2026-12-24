@echo off
setlocal
call "D:\Program\VSBuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
cd /d "%~dp0"
if not exist bin mkdir bin
if not exist obj mkdir obj
set F=/nologo /O2 /EHsc /std:c++17 /utf-8 /W3 /MT /DUNICODE /D_UNICODE /DNOMINMAX /Foobj\
if "%1"=="probe" goto probe
if "%1"=="vdprobe" goto vdprobe
if "%1"=="settings" goto settings
if "%1"=="setup" goto setup
rc /nologo /fo obj\app.res src\app.rc || exit /b 1
cl %F% src\DesktopTilt.cpp obj\app.res /Fe:bin\DesktopTilt.exe /link /SUBSYSTEM:WINDOWS || exit /b 1
if "%1"=="main" exit /b 0
:settings
rc /nologo /fo obj\settings.res src\settings.rc || exit /b 1
cl %F% /Ivendor\micula\include src\settings.cpp obj\settings.res /Fe:bin\DesktopTiltSettings.exe /link /SUBSYSTEM:WINDOWS || exit /b 1
if "%1"=="settings" exit /b 0
:setup
rem Carries the two programs just built. Loads DLLs from System32 only: it runs elevated from the Downloads folder.
rc /nologo /fo obj\setup.res src\setup.rc || exit /b 1
cl %F% /Ivendor\micula\include src\setup.cpp obj\setup.res /Fe:bin\DesktopTiltSetup.exe /link /SUBSYSTEM:WINDOWS /DEPENDENTLOADFLAG:0x800 || exit /b 1
if "%1"=="setup" exit /b 0
:probe
cl %F% test\probe.cpp /Fe:obj\probe.exe /link /SUBSYSTEM:CONSOLE || exit /b 1
exit /b 0
:vdprobe
cl %F% test\vdprobe.cpp /Fe:obj\vdprobe.exe /link /SUBSYSTEM:CONSOLE || exit /b 1
