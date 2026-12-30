@echo off
setlocal
rem The newest Visual Studio or its build tools, wherever they are.
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set VS=%%i
if not defined VS (echo The C++ build tools of Visual Studio were not found & exit /b 1)
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
cd /d "%~dp0"
if not exist bin mkdir bin
if not exist obj mkdir obj
set F=/nologo /O2 /EHsc /std:c++17 /utf-8 /W3 /MT /DUNICODE /D_UNICODE /DNOMINMAX /Foobj\
rem For what is shipped, on top.
set H=/sdl /guard:cf
rem The manifest inside the exe. With none, Windows takes one that lies beside the exe, or a "<exe>.local",
rem as telling it where to load DLLs from: any file that lands in the Downloads folder beside the installer.
set M=/MANIFEST:EMBED /MANIFESTUAC:"level='asInvoker' uiAccess='false'"
if "%1"=="probe" goto probe
if "%1"=="vdprobe" goto vdprobe
if "%1"=="monprobe" goto monprobe
if "%1"=="placeprobe" goto placeprobe
if "%1"=="spread" goto spread
if "%1"=="narrow" goto narrow
if "%1"=="find" goto find
if "%1"=="settings" goto settings
if "%1"=="setup" goto setup
if "%1"=="recording" goto recording
rc /nologo /fo obj\app.res src\app.rc || exit /b 1
cl %F% %H% src\DesktopTilt.cpp obj\app.res /Fe:bin\DesktopTilt.exe /link /SUBSYSTEM:WINDOWS /guard:cf /CETCOMPAT %M% || exit /b 1
if "%1"=="main" exit /b 0
:settings
rc /nologo /fo obj\settings.res src\settings.rc || exit /b 1
cl %F% %H% /Ivendor\micula\include src\settings.cpp obj\settings.res /Fe:bin\DesktopTiltSettings.exe /link /SUBSYSTEM:WINDOWS /guard:cf /CETCOMPAT %M% || exit /b 1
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
:monprobe
cl %F% test\monprobe.cpp /Fe:obj\monprobe.exe /link /SUBSYSTEM:CONSOLE || exit /b 1
exit /b 0
:placeprobe
cl %F% test\placeprobe.cpp /Fe:obj\placeprobe.exe /link /SUBSYSTEM:CONSOLE || exit /b 1
exit /b 0
rem What src\spread.h works out, checked by itself. It shows nothing, so it can run anywhere.
:spread
cl %F% test\spread.cpp /Fe:obj\spread.exe /link /SUBSYSTEM:CONSOLE || exit /b 1
obj\spread.exe
exit /b %errorlevel%
rem Where the tilt layout is on a narrow screen (src\narrow.h), checked by itself, as above.
:narrow
cl %F% test\narrow.cpp /Fe:obj\narrow.exe /link /SUBSYSTEM:CONSOLE || exit /b 1
obj\narrow.exe
exit /b %errorlevel%
rem The same for src\find.h.
:find
cl %F% test\find.cpp /Fe:obj\find.exe /link /SUBSYSTEM:CONSOLE || exit /b 1
obj\find.exe
exit /b %errorlevel%
:recording
rem The special build that can record, in a folder of its own. Its settings files are the ordinary ones and four entries more.
if not exist bin-recording mkdir bin-recording
if not exist obj\recording mkdir obj\recording
for %%f in (DesktopTilt.ini DesktopTilt.en.ini) do copy /b /y bin\%%f + src\recording\%%f bin-recording\%%f >nul || exit /b 1
set R=%F:/Foobj\=/Foobj\recording\% %H% /DDESKTOPTILT_RECORDING
rc /nologo /fo obj\recording\app.res src\app.rc || exit /b 1
cl %R% src\DesktopTilt.cpp obj\recording\app.res /Fe:bin-recording\DesktopTilt.exe /link /SUBSYSTEM:WINDOWS /guard:cf /CETCOMPAT %M% || exit /b 1
rc /nologo /dDESKTOPTILT_RECORDING /fo obj\recording\settings.res src\settings.rc || exit /b 1
cl %R% /Ivendor\micula\include src\settings.cpp obj\recording\settings.res /Fe:bin-recording\DesktopTiltSettings.exe /link /SUBSYSTEM:WINDOWS /guard:cf /CETCOMPAT %M% || exit /b 1
