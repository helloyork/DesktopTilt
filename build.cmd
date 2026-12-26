@echo off
setlocal
rem The newest Visual Studio or its build tools, wherever they are.
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set VS=%%i
if not defined VS (echo The C++ build tools of Visual Studio were not found & exit /b 1)
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
cd /d "%~dp0"
if not exist bin mkdir bin
if not exist obj mkdir obj
set F=/nologo /O2 /EHsc /std:c++20 /utf-8 /W3 /MT /DUNICODE /D_UNICODE /DNOMINMAX /Foobj\
rem For what is shipped, on top.
set H=/sdl /guard:cf
rem The manifest inside the exe. With none, Windows takes one that lies beside the exe, or a "<exe>.local",
rem as telling it where to load DLLs from: any file that lands in the Downloads folder beside the installer.
set M=/MANIFEST:EMBED /MANIFESTUAC:"level='asInvoker' uiAccess='false'"
if "%1"=="probe" goto probe
if "%1"=="vdprobe" goto vdprobe
if "%1"=="settings" goto settings
if "%1"=="setup" goto setup
if "%1"=="recording" goto recording
if "%1"=="testmain" goto testmain
rc /nologo /fo obj\app.res src\app.rc || exit /b 1
cl %F% %H% src\DesktopTilt.cpp obj\app.res /Fe:bin\DesktopTilt.exe /link /SUBSYSTEM:WINDOWS /guard:cf /CETCOMPAT %M% /DEPENDENTLOADFLAG:0x800 || exit /b 1
if "%1"=="main" exit /b 0
:settings
rc /nologo /fo obj\settings.res src\settings.rc || exit /b 1
cl %F% %H% /Ivendor\micula\include src\settings.cpp obj\settings.res /Fe:bin\DesktopTiltSettings.exe /link /SUBSYSTEM:WINDOWS /guard:cf /CETCOMPAT %M% /DEPENDENTLOADFLAG:0x800 || exit /b 1
if "%1"=="settings" exit /b 0
:setup
rem Never with recording: what is installed runs as administrator (src\app.h).
findstr /m /i "record_ mfreadwrite" bin\DesktopTilt.exe bin\DesktopTiltSettings.exe && (echo bin\ holds a build with recording & exit /b 1)
rem Carries the two programs just built. Loads DLLs from System32 only: it runs elevated from the Downloads folder.
rc /nologo /fo obj\setup.res src\setup.rc || exit /b 1
cl %F% %H% /Ivendor\micula\include src\setup.cpp obj\setup.res /Fe:bin\DesktopTiltSetup.exe /link /SUBSYSTEM:WINDOWS /guard:cf /CETCOMPAT %M% /DEPENDENTLOADFLAG:0x800 || exit /b 1
if "%1"=="setup" exit /b 0
:probe
cl %F% test\probe.cpp /Fe:obj\probe.exe /link /SUBSYSTEM:CONSOLE || exit /b 1
exit /b 0
:vdprobe
cl %F% test\vdprobe.cpp /Fe:obj\vdprobe.exe /link /SUBSYSTEM:CONSOLE || exit /b 1
exit /b 0
:recording
rem The special build that can record, in a folder of its own. Its settings files are the ordinary ones and four entries more.
if not exist bin-recording mkdir bin-recording
if not exist obj\recording mkdir obj\recording
for %%f in (DesktopTilt.ini DesktopTilt.en.ini) do copy /b /y bin\%%f + src\recording\%%f bin-recording\%%f >nul || exit /b 1
set R=%F:/Foobj\=/Foobj\recording\% %H% /DDESKTOPTILT_RECORDING
rc /nologo /fo obj\recording\app.res src\app.rc || exit /b 1
cl %R% src\DesktopTilt.cpp obj\recording\app.res /Fe:bin-recording\DesktopTilt.exe /link /SUBSYSTEM:WINDOWS /guard:cf /CETCOMPAT %M% /DEPENDENTLOADFLAG:0x800 || exit /b 1
rc /nologo /dDESKTOPTILT_RECORDING /fo obj\recording\settings.res src\settings.rc || exit /b 1
cl %R% /Ivendor\micula\include src\settings.cpp obj\recording\settings.res /Fe:bin-recording\DesktopTiltSettings.exe /link /SUBSYSTEM:WINDOWS /guard:cf /CETCOMPAT %M% /DEPENDENTLOADFLAG:0x800 || exit /b 1
exit /b 0

:testmain
if not exist bin-testing mkdir bin-testing
if not exist obj\testing mkdir obj\testing
copy /y bin\DesktopTilt.ini bin-testing\DesktopTilt.ini >nul || exit /b 1
copy /y bin\DesktopTilt.en.ini bin-testing\DesktopTilt.en.ini >nul || exit /b 1
rc /nologo /fo obj\testing\app.res src\app.rc || exit /b 1
cl %F:/Foobj\=/Foobj\testing\% %H% /DDESKTOPTILT_ENABLE_TESTS src\DesktopTilt.cpp obj\testing\app.res /Fe:bin-testing\DesktopTilt.exe /link /SUBSYSTEM:WINDOWS /guard:cf /CETCOMPAT %M% /DEPENDENTLOADFLAG:0x800 || exit /b 1
exit /b 0
