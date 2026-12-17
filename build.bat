@echo off
setlocal
set ZIG=zig
where zig >nul 2>nul
if errorlevel 1 (
    if exist "%LOCALAPPDATA%\Microsoft\WinGet\Links\zig.exe" (
        set "ZIG=%LOCALAPPDATA%\Microsoft\WinGet\Links\zig.exe"
    )
)

"%ZIG%" rc /fo src\resource.res src\resource.rc
if errorlevel 1 (
    echo Resource build failed!
    exit /b 1
)

"%ZIG%" c++ -target x86_64-windows-gnu -std=c++20 -O2 -s -Wl,--subsystem,windows ^
  -fno-exceptions -fno-rtti ^
  -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN -DNOMINMAX ^
  src\main.cpp src\config.cpp src\energy_driver.cpp src\wmi_client.cpp ^
  src\features.cpp src\smart_fn_lock.cpp src\listeners.cpp src\osd.cpp src\flyout.cpp ^
  src\lucide_icons.cpp src\software_disabler.cpp src\onboarding.cpp src\about.cpp src\resource.res ^
  -luser32 -lshell32 -lgdi32 -ld2d1 -ldwrite -ldwmapi ^
  -lole32 -loleaut32 -lwbemuuid -luuid -ladvapi32 -lpowrprof -lkernel32 -lversion -lwinhttp -lwindowscodecs ^
  -o TrayLLT.exe

if errorlevel 1 (
    echo Build failed!
    exit /b 1
)

for %%I in (TrayLLT.exe) do echo Built TrayLLT.exe (%%~zI bytes)
