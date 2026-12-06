@echo off
setlocal
if "%~1"=="" (
    >&2 echo Usage: build.cmd WEBVIEW2_SDK_DIR [OUTPUT_DIR]
    exit /b 2
)
set "sdk=%~f1\build\native"
set "out=%~dp0..\..\artifacts\windows-x64"
if not "%~2"=="" set "out=%~f2"
if not exist "%sdk%\x64\WebView2LoaderStatic.lib" exit /b 2
if not exist "%out%" mkdir "%out%" || exit /b 1
pushd "%~dp0" || exit /b 1
rc /nologo /fo "%out%\ZOVIO.res" ZOVIO.rc || goto :failed
cl /nologo /std:c++20 /EHsc /MT /O2 /W4 /utf-8 /DUNICODE /D_UNICODE /I"%sdk%\include" /Fo"%out%\ZOVIO.obj" /Fe"%out%\ZOVIO.exe" main.cpp "%out%\ZOVIO.res" "%sdk%\x64\WebView2LoaderStatic.lib" /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib comctl32.lib shell32.lib ole32.lib oleaut32.lib advapi32.lib version.lib shlwapi.lib || goto :failed
copy /y "%~f1\LICENSE.txt" "%out%\WebView2-LICENSE.txt" >nul || goto :failed
del "%out%\ZOVIO.obj" "%out%\ZOVIO.res"
popd
exit /b 0
:failed
popd
exit /b 1
