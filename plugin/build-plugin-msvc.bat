@echo off
rem Builds WDBatteryPlugin.dll (the TrafficMonitor plugin) and the three tests.
rem Same toolchain as the upstream build-msvc.bat: Visual Studio 2019 or newer with the
rem "Desktop development with C++" workload. Run it from any prompt.
rem
rem The upstream sources are used as they are: this script only adds the plugin sources and
rem the plugin-side stubs for the two points that are coupled to the upstream UI.
setlocal enabledelayedexpansion
cd /d "%~dp0.."

where cl.exe >nul 2>&1
if %ERRORLEVEL% equ 0 goto COMPILE
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
    for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS_DIR=%%i"
)
if defined VS_DIR if exist "!VS_DIR!\VC\Auxiliary\Build\vcvarsall.bat" (
    call "!VS_DIR!\VC\Auxiliary\Build\vcvarsall.bat" x64 >nul || exit /b 1
    goto COMPILE
)
echo Visual Studio with the C++ x64 tools was not found.
echo Install the "Desktop development with C++" workload, or build with build.bat (MinGW-w64).
exit /b 1

:COMPILE
if not exist build_plugin mkdir build_plugin
if not exist build_plugin\tests mkdir build_plugin\tests
del /q build_plugin\*.obj >nul 2>&1
del /q build_plugin\tests\*.obj >nul 2>&1

rem The plugin shell, the presentation core, the upstream seam stubs and the upstream
rem portable core (device state, driver layer, protocol layer). The upstream UI and app
rem translation units are not part of this product.
set SOURCES=
for %%f in (plugin\*.cpp) do set SOURCES=!SOURCES! %%f
for %%f in (src\devices.cpp src\hid.cpp) do set SOURCES=!SOURCES! %%f
rem The upstream Fast Pair parser (src\drivers\fastpair.cpp) is left out on purpose: the
rem plugin has its own (plugin\fast_pair.cpp), so that it sees every advertisement the
rem upstream watcher receives. The upstream sources themselves stay untouched.
for %%f in (src\drivers\*.cpp) do if /I not "%%f"=="src\drivers\fastpair.cpp" set SOURCES=!SOURCES! %%f

cl.exe /nologo /std:c++17 /permissive- /O2 /EHsc /utf-8 /W3 /MT ^
    /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /D_UNICODE /DUNICODE /D_WIN32_WINNT=0x0A00 /DWINVER=0x0A00 ^
    /I src /I src\drivers /I plugin ^
    /c !SOURCES! /Fobuild_plugin\ || exit /b 1

rem The DLL: the host loads it and looks up TMPluginGetInstance.
link.exe /nologo /DLL /SUBSYSTEM:WINDOWS /OPT:REF ^
    build_plugin\*.obj ^
    hid.lib setupapi.lib cfgmgr32.lib ole32.lib oleaut32.lib comctl32.lib gdi32.lib user32.lib shell32.lib advapi32.lib ^
    runtimeobject.lib ws2_32.lib winhttp.lib bcrypt.lib version.lib bluetoothapis.lib d3d11.lib dxgi.lib d2d1.lib dcomp.lib dwmapi.lib ^
    /OUT:build_plugin\WDBatteryPlugin.dll || exit /b 1
echo Built build_plugin\WDBatteryPlugin.dll

rem The presentation core test: the core alone, no Windows and no device.
cl.exe /nologo /std:c++17 /permissive- /O2 /EHsc /utf-8 /W3 /MT ^
    /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS ^
    /I plugin /I src ^
    /c plugin\slot_model.cpp plugin\tests\presentation_core_test.cpp /Fobuild_plugin\tests\ || exit /b 1
link.exe /nologo /SUBSYSTEM:CONSOLE /OPT:REF ^
    build_plugin\tests\slot_model.obj build_plugin\tests\presentation_core_test.obj ^
    /OUT:build_plugin\tests\presentation_core_test.exe || exit /b 1
echo Built build_plugin\tests\presentation_core_test.exe

rem The configuration test: the bindings, the configuration text and the configuration file.
cl.exe /nologo /std:c++17 /permissive- /O2 /EHsc /utf-8 /W3 /MT ^
    /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /D_UNICODE /DUNICODE ^
    /I plugin /I src ^
    /c plugin\tests\config_roundtrip_test.cpp /Fobuild_plugin\tests\ || exit /b 1
link.exe /nologo /SUBSYSTEM:CONSOLE /OPT:REF ^
    build_plugin\slot_model.obj build_plugin\plugin_config.obj build_plugin\config_store.obj ^
    build_plugin\tests\config_roundtrip_test.obj ^
    /OUT:build_plugin\tests\config_roundtrip_test.exe || exit /b 1
echo Built build_plugin\tests\config_roundtrip_test.exe

rem The options dialog test: opens the dialog and looks inside it.
cl.exe /nologo /std:c++17 /permissive- /O2 /EHsc /utf-8 /W3 /MT ^
    /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /D_UNICODE /DUNICODE /D_WIN32_WINNT=0x0A00 /DWINVER=0x0A00 ^
    /I plugin /I src ^
    /c plugin\tests\options_dialog_test.cpp /Fobuild_plugin\tests\ || exit /b 1
link.exe /nologo /SUBSYSTEM:CONSOLE /OPT:REF ^
    build_plugin\slot_model.obj build_plugin\options_dialog.obj build_plugin\tests\options_dialog_test.obj ^
    user32.lib gdi32.lib comctl32.lib ^
    /OUT:build_plugin\tests\options_dialog_test.exe || exit /b 1
echo Built build_plugin\tests\options_dialog_test.exe

rem The real-device probe: reads the devices once and prints them (development tool).
cl.exe /nologo /std:c++17 /permissive- /O2 /EHsc /utf-8 /W3 /MT ^
    /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /D_UNICODE /DUNICODE /D_WIN32_WINNT=0x0A00 /DWINVER=0x0A00 ^
    /I src /I src\drivers /I plugin ^
    /c plugin\tests\real_device_probe.cpp /Fobuild_plugin\tests\ || exit /b 1
link.exe /nologo /SUBSYSTEM:CONSOLE /OPT:REF ^
    build_plugin\*.obj build_plugin\tests\real_device_probe.obj ^
    hid.lib setupapi.lib cfgmgr32.lib ole32.lib oleaut32.lib comctl32.lib gdi32.lib user32.lib shell32.lib advapi32.lib ^
    runtimeobject.lib ws2_32.lib winhttp.lib bcrypt.lib version.lib bluetoothapis.lib d3d11.lib dxgi.lib d2d1.lib dcomp.lib dwmapi.lib ^
    /OUT:build_plugin\tests\real_device_probe.exe || exit /b 1
echo Built build_plugin\tests\real_device_probe.exe

rem The fake-host test: the same objects as the DLL, plus a test main.
cl.exe /nologo /std:c++17 /permissive- /O2 /EHsc /utf-8 /W3 /MT ^
    /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /D_UNICODE /DUNICODE /D_WIN32_WINNT=0x0A00 /DWINVER=0x0A00 ^
    /I src /I src\drivers /I plugin ^
    /c plugin\tests\fake_host_test.cpp /Fobuild_plugin\tests\ || exit /b 1

link.exe /nologo /SUBSYSTEM:CONSOLE /OPT:REF ^
    build_plugin\*.obj build_plugin\tests\fake_host_test.obj ^
    hid.lib setupapi.lib cfgmgr32.lib ole32.lib oleaut32.lib comctl32.lib gdi32.lib user32.lib shell32.lib advapi32.lib ^
    runtimeobject.lib ws2_32.lib winhttp.lib bcrypt.lib version.lib bluetoothapis.lib d3d11.lib dxgi.lib d2d1.lib dcomp.lib dwmapi.lib ^
    /OUT:build_plugin\tests\fake_host_test.exe || exit /b 1
echo Built build_plugin\tests\fake_host_test.exe

rem The source-map test: the texts the upstream drivers report and the source they map to.
cl.exe /nologo /std:c++17 /permissive- /O2 /EHsc /utf-8 /W3 /MT ^
    /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /D_UNICODE /DUNICODE ^
    /I plugin /I src ^
    /c plugin\source_map.cpp plugin\tests\source_map_test.cpp /Fobuild_plugin\tests\ || exit /b 1
link.exe /nologo /SUBSYSTEM:CONSOLE /OPT:REF ^
    build_plugin\tests\source_map.obj build_plugin\tests\source_map_test.obj ^
    /OUT:build_plugin\tests\source_map_test.exe || exit /b 1
echo Built build_plugin\tests\source_map_test.exe

rem The DLL load test: the host contract on the built DLL and the driver set inside it.
cl.exe /nologo /std:c++17 /permissive- /O2 /EHsc /utf-8 /W3 /MT ^
    /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /D_UNICODE /DUNICODE /D_WIN32_WINNT=0x0A00 /DWINVER=0x0A00 ^
    /I src /I src\drivers /I plugin ^
    /c plugin\tests\dll_load_test.cpp /Fobuild_plugin\tests\ || exit /b 1
link.exe /nologo /SUBSYSTEM:CONSOLE /OPT:REF ^
    build_plugin\tests\dll_load_test.obj ^
    /OUT:build_plugin\tests\dll_load_test.exe || exit /b 1
echo Built build_plugin\tests\dll_load_test.exe

rem The Fast Pair test: the parse of an advertisement, the keys of the parts and the
rem configuration that keeps the names the user gave the broadcast groups.
cl.exe /nologo /std:c++17 /permissive- /O2 /EHsc /utf-8 /W3 /MT ^
    /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /D_UNICODE /DUNICODE /D_WIN32_WINNT=0x0A00 /DWINVER=0x0A00 ^
    /I plugin /I src /I src\drivers ^
    /c plugin\tests\fast_pair_test.cpp /Fobuild_plugin\tests\ || exit /b 1
link.exe /nologo /SUBSYSTEM:CONSOLE /OPT:REF ^
    build_plugin\slot_model.obj build_plugin\plugin_config.obj build_plugin\fast_pair.obj build_plugin\tests\fast_pair_test.obj ^
    /OUT:build_plugin\tests\fast_pair_test.exe || exit /b 1
echo Built build_plugin\tests\fast_pair_test.exe
