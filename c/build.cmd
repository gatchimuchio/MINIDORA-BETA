@echo off
setlocal enableextensions disabledelayedexpansion
pushd "%~dp0" || exit /b 1

where cl.exe >nul 2>nul
if not errorlevel 1 goto build

set "vswhere=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%vswhere%" goto no_compiler
set "vsinstall="
for /f "usebackq delims=" %%i in (`"%vswhere%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "vsinstall=%%i"
if not defined vsinstall goto no_compiler
if not exist "%vsinstall%\Common7\Tools\VsDevCmd.bat" goto no_compiler
call "%vsinstall%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 >nul
if errorlevel 1 goto failed

:build
if not exist "build\." mkdir "build"
if not exist "build\obj\." mkdir "build\obj"
pushd "build" || goto failed
cl.exe /nologo /std:c17 /utf-8 /W4 /WX /O2 /MT /I..\src /I..\include /c /Foobj\ ^
    ..\src\session.c ..\src\common\json.c ..\src\common\artifact.c ..\src\common\choice.c ^
    ..\src\input\input.c ..\src\input\document_media.c ..\src\input\document_pdf_win.c ..\src\input\document_ocr_win.c ..\src\input\surface.c ..\src\input\fiction_request.c ..\src\core\fiction.c ..\src\input\spanish_request.c ..\src\core\spanish.c ..\src\core\notice_time.c ..\src\input\web.c ..\src\input\web_catalog.c ..\src\core\core.c ..\src\core\meaning_quantity.c ..\src\core\condition.c ..\src\core\relation.c ..\src\core\relation_document.c ..\src\core\journal.c ..\src\core\legacy_state.c ..\src\core\purpose.c ..\src\core\effect.c ..\src\core\knowledge.c ..\src\core\grounding.c ..\src\core\special_math.c ..\src\core\special_csv.c ..\src\core\special_json_diff.c ..\src\core\special_code.c ..\src\core\special_int.c ..\src\core\special_science.c ..\src\core\special_decision.c ..\src\core\goal.c ..\src\core\actor_memory.c ..\src\core\special_graphics.c ..\src\core\graphics_codec.c ..\src\core\special_chart.c ..\src\core\special_wasm.c ..\src\core\document.c ..\src\core\web_receipt.c ..\src\core\web_query.c ..\src\core\web_privacy.c ..\src\input\web_content.c ..\src\core\chat.c ..\src\core\language.c ..\src\core\lexicon.c ..\src\core\senses.c ..\src\core\composition.c ..\src\output\output.c ..\src\output\speech.c ..\src\input\voice.c ..\src\input\voice_record.c
if errorlevel 1 goto build_failed
cl.exe /nologo /std:c17 /utf-8 /W4 /WX /O2 /MT /I..\src /I..\include /c /Fomain.obj ..\src\main.c
if errorlevel 1 goto build_failed
cl.exe /nologo /std:c17 /utf-8 /W4 /WX /O2 /MT /I..\src /I..\include /c /Foobj\ ..\src\input\http_browser.c
if errorlevel 1 goto build_failed
lib.exe /nologo /out:minidora.lib obj\*.obj
if errorlevel 1 goto build_failed
link.exe /nologo /out:minidora.exe main.obj obj\*.obj bcrypt.lib winsqlite3.lib ws2_32.lib winmm.lib /STACK:2097152
if errorlevel 1 goto build_failed
popd
popd
exit /b 0

:build_failed
popd
popd
exit /b 1

:no_compiler
>&2 echo Building MiniDora requires MSVC and the Windows SDK.
:failed
popd
exit /b 1
