@echo off
setlocal
set "EXIT_CODE=0"

for %%I in ("%~dp0..") do set "REPO=%%~fI"
pushd "%REPO%" >nul || (
    echo ERROR: Cannot enter repository root "%REPO%".
    exit /b 1
)

set "SRC=src"
set "OBJ=build\obj"
set "OUT=runtime"
set "GEN=build\generated"

echo === Step 0: Verify vendor\lixing-components\release.json SHA-256 ===
powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -Command ^
  "$ErrorActionPreference='Stop'; $rel=Get-Content 'vendor\lixing-components\release.json' -Raw | ConvertFrom-Json; foreach($p in $rel.files.PSObject.Properties){ $fp=Join-Path 'vendor\lixing-components' $p.Name; if(-not (Test-Path $fp)){ throw ('Missing vendor file: ' + $fp) }; $h=(Get-FileHash $fp -Algorithm SHA256).Hash.ToLowerInvariant(); if($h -ne $p.Value.ToLowerInvariant()){ throw ('SHA-256 mismatch: ' + $fp) } }"
if errorlevel 1 (
    echo ERROR: vendor\lixing-components integrity verification failed.
    set "EXIT_CODE=1"
    goto :cleanup
)

echo === Step 0.5: Resolve WebView2 SDK ===
set "WV2_INC_DIR="
set "WV2_LIB_DIR="
if defined WV2INC (
    if exist "%WV2INC%\WebView2.h" if exist "%WV2INC%\WebView2LoaderStatic.lib" (
        set "WV2_INC_DIR=%WV2INC%"
        set "WV2_LIB_DIR=%WV2INC%"
    ) else if exist "%WV2INC%\build\native\include\WebView2.h" if exist "%WV2INC%\build\native\x64\WebView2LoaderStatic.lib" (
        set "WV2_INC_DIR=%WV2INC%\build\native\include"
        set "WV2_LIB_DIR=%WV2INC%\build\native\x64"
    ) else (
        echo ERROR: WV2INC is set to "%WV2INC%" but WebView2.h / WebView2LoaderStatic.lib were not found in flat or NuGet layout.
        set "EXIT_CODE=1"
        goto :cleanup
    )
) else (
    if not exist "build\webview2-sdk\WebView2.h" goto :fetch_wv2
    if not exist "build\webview2-sdk\WebView2LoaderStatic.lib" goto :fetch_wv2
    if not exist "build\webview2-sdk\LICENSE.txt" goto :fetch_wv2
    goto :use_local_wv2
:fetch_wv2
    powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "tools\fetch_webview2_sdk.ps1" -TargetDir "%REPO%\build\webview2-sdk"
    if errorlevel 1 (
        echo ERROR: Failed to bootstrap WebView2 SDK. You can also supply a local SDK folder via WV2INC.
        set "EXIT_CODE=1"
        goto :cleanup
    )
:use_local_wv2
    set "WV2_INC_DIR=%REPO%\build\webview2-sdk"
    set "WV2_LIB_DIR=%REPO%\build\webview2-sdk"
)

echo === Step 0.8: Locate MSVC and Windows SDK Toolchain ===
set "PF86=%ProgramFiles(x86)%"
if not defined PF86 set "PF86=C:\Program Files (x86)"
set "VSWHERE=%PF86%\Microsoft Visual Studio\Installer\vswhere.exe"

where cl.exe >nul 2>&1
if not errorlevel 1 goto :msvc_ready

set "VCVARS="
if exist "%VSWHERE%" goto :use_vswhere
goto :try_fallback_vs
:use_vswhere
for /f "usebackq delims=" %%V in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
    if exist "%%V\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%%V\VC\Auxiliary\Build\vcvars64.bat"
)
:try_fallback_vs
if not defined VCVARS if exist "%ProgramFiles%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "%ProgramFiles%\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "%ProgramFiles%\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "%ProgramFiles%\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "%PF86%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%PF86%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"

if not defined VCVARS (
    echo ERROR: MSVC C++ x64 Build Tools vcvars64.bat not found.
    set "EXIT_CODE=1"
    goto :cleanup
)
call "%VCVARS%" >nul
if errorlevel 1 (
    echo ERROR: vcvars64.bat initialization failed.
    set "EXIT_CODE=1"
    goto :cleanup
)
:msvc_ready

where fxc.exe >nul 2>&1
if not errorlevel 1 goto :sdk_ready

set "KIT="
for /f "tokens=2,*" %%A in ('reg query "HKLM\SOFTWARE\WOW6432Node\Microsoft\Windows Kits\Installed Roots" /v KitsRoot10 2^>nul ^| findstr /i KitsRoot10') do set "KIT=%%B"
if not defined KIT for /f "tokens=2,*" %%A in ('reg query "HKLM\SOFTWARE\Microsoft\Windows Kits\Installed Roots" /v KitsRoot10 2^>nul ^| findstr /i KitsRoot10') do set "KIT=%%B"
if not defined KIT set "KIT=%PF86%\Windows Kits\10"
set "KITVER="
if exist "%KIT%\bin" for /f "delims=" %%K in ('dir /b /ad /on "%KIT%\bin\10.*" 2^>nul') do (
    if exist "%KIT%\Include\%%K\um\windows.h" if exist "%KIT%\Lib\%%K\um\x64\user32.lib" if exist "%KIT%\bin\%%K\x64\fxc.exe" if exist "%KIT%\bin\%%K\x64\rc.exe" set "KITVER=%%K"
)
if defined KITVER set "PATH=%KIT%\bin\%KITVER%\x64;%PATH%"
:sdk_ready

where cl.exe >nul 2>&1 || (echo ERROR: cl.exe not available.& set "EXIT_CODE=1" & goto :cleanup)
where rc.exe >nul 2>&1 || (echo ERROR: rc.exe not available.& set "EXIT_CODE=1" & goto :cleanup)
where fxc.exe >nul 2>&1 || (echo ERROR: fxc.exe not available in Windows 10/11 SDK.& set "EXIT_CODE=1" & goto :cleanup)

if exist "%OBJ%" rmdir /s /q "%OBJ%"
if exist "%GEN%" rmdir /s /q "%GEN%"
mkdir "%OBJ%" || (set "EXIT_CODE=1" & goto :cleanup)
mkdir "%GEN%" || (set "EXIT_CODE=1" & goto :cleanup)
if not exist "%OUT%" mkdir "%OUT%" || (set "EXIT_CODE=1" & goto :cleanup)

echo === Step 1: Compile HLSL Shaders via fxc.exe ===
set "HLSL=%SRC%\renderer\shaders.hlsl"
fxc /nologo /O3 /T cs_5_0 /E CS_UnpackFrame /Vn g_CS_UnpackFrame /Fh "%GEN%\cs_unpack.h" "%HLSL%" || (set "EXIT_CODE=1" & goto :cleanup)
fxc /nologo /O3 /T cs_5_0 /E CS_DownsampleGuide /Vn g_CS_DownsampleGuide /Fh "%GEN%\cs_downsample.h" "%HLSL%" || (set "EXIT_CODE=1" & goto :cleanup)
fxc /nologo /O3 /T cs_5_0 /E CS_FlowPyramidLevel /Vn g_CS_FlowPyramidLevel /Fh "%GEN%\cs_flow_level.h" "%HLSL%" || (set "EXIT_CODE=1" & goto :cleanup)
fxc /nologo /O3 /T cs_5_0 /E CS_FlowBilateralFilter /Vn g_CS_FlowBilateralFilter /Fh "%GEN%\cs_flow_smooth.h" "%HLSL%" || (set "EXIT_CODE=1" & goto :cleanup)
fxc /nologo /O3 /T vs_5_0 /E VS_FullscreenQuad /Vn g_VS_FullscreenQuad /Fh "%GEN%\vs_quad.h" "%HLSL%" || (set "EXIT_CODE=1" & goto :cleanup)
fxc /nologo /O3 /T ps_5_0 /E PS_InterpolateComposite /Vn g_PS_InterpolateComposite /Fh "%GEN%\ps_composite.h" "%HLSL%" || (set "EXIT_CODE=1" & goto :cleanup)

echo === Step 2: Compile Win32 Resources ===
rc /nologo /c 65001 /I"%SRC%" /fo "%OBJ%\resources.res" "%SRC%\resources.rc" || (set "EXIT_CODE=1" & goto :cleanup)

echo === Step 3: Compile Native C++20 Sources via Response Files ===
set "WV2_INC_RSP=%WV2_INC_DIR:\=/%"
set "WV2_LIB_RSP=%WV2_LIB_DIR:\=/%"
(
    echo /nologo /std:c++20 /O1 /Os /GL /GR- /EHs-c- /D_HAS_EXCEPTIONS=0 /D_USE_STD_VECTOR_ALGORITHMS=0
    echo /Gy /Gw /Zc:inline /MT /W3 /utf-8 /DUNICODE /D_UNICODE /DNOMINMAX /D_DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR
    echo "/I%WV2_INC_RSP%"
    echo /Isrc
    echo /Ibuild/generated
    echo src/core/json.cpp
    echo src/core/pak_loader.cpp
    echo src/core/config_log.cpp
    echo src/behavior/behavior_engine.cpp
    echo src/signals/wasapi_meter.cpp
    echo src/signals/chatgpt_uia.cpp
    echo src/signals/system_signals.cpp
    echo src/http/http_server.cpp
    echo src/ui/tray_menu.cpp
    echo src/ui/settings_window.cpp
    echo src/win/pet_window.cpp
    echo src/main.cpp
    echo /Fo:build/obj/
) > "%OBJ%\compile_size.rsp"

(
    echo /nologo /std:c++20 /O2 /Oi /Ot /GL /GR- /EHs-c- /D_HAS_EXCEPTIONS=0 /D_USE_STD_VECTOR_ALGORITHMS=0
    echo /Gy /Gw /Zc:inline /MT /W3 /utf-8 /DUNICODE /D_UNICODE /DNOMINMAX /D_DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR
    echo "/I%WV2_INC_RSP%"
    echo /Isrc
    echo /Ibuild/generated
    echo src/renderer/d3d_engine.cpp
    echo /Fo:build/obj/
) > "%OBJ%\compile_fast.rsp"

cl /c "@%OBJ%\compile_size.rsp" || (set "EXIT_CODE=1" & goto :cleanup)
cl /c "@%OBJ%\compile_fast.rsp" || (set "EXIT_CODE=1" & goto :cleanup)

echo === Step 4: Link FatFishPet.exe ===
(
    echo /nologo /SUBSYSTEM:WINDOWS /LTCG /OPT:REF /OPT:ICF=10 /NODEFAULTLIB:libucrt.lib
    echo "/LIBPATH:%WV2_LIB_RSP%"
    echo build/obj/json.obj
    echo build/obj/pak_loader.obj
    echo build/obj/config_log.obj
    echo build/obj/behavior_engine.obj
    echo build/obj/wasapi_meter.obj
    echo build/obj/chatgpt_uia.obj
    echo build/obj/system_signals.obj
    echo build/obj/http_server.obj
    echo build/obj/d3d_engine.obj
    echo build/obj/tray_menu.obj
    echo build/obj/settings_window.obj
    echo build/obj/pet_window.obj
    echo build/obj/main.obj
    echo build/obj/resources.res
    echo "/OUT:%OUT%/FatFishPet.new.exe"
    echo "%WV2_LIB_RSP%/WebView2LoaderStatic.lib"
    echo ucrt.lib user32.lib gdi32.lib shell32.lib shlwapi.lib ole32.lib oleaut32.lib advapi32.lib
    echo dwmapi.lib ws2_32.lib wtsapi32.lib d3d11.lib dxgi.lib dcomp.lib d2d1.lib dwrite.lib
    echo mfplat.lib mfreadwrite.lib mfuuid.lib bcrypt.lib
) > "%OBJ%\link.rsp"

link "@%OBJ%\link.rsp" || (set "EXIT_CODE=1" & goto :cleanup)

move /y "%OUT%\FatFishPet.new.exe" "%OUT%\FatFishPet.exe" >nul
if errorlevel 1 (
    echo ERROR: Could not replace "%OUT%\FatFishPet.exe". Close any running instance and retry.
    if exist "%OUT%\FatFishPet.new.exe" del /f /q "%OUT%\FatFishPet.new.exe" >nul 2>&1
    set "EXIT_CODE=1"
    goto :cleanup
)

echo === Build Succeeded: %REPO%\%OUT%\FatFishPet.exe ===
dir "%OUT%\FatFishPet.exe"

:cleanup
popd >nul
exit /b %EXIT_CODE%
