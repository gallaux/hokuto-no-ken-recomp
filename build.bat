@echo off
rem Builds build-window\game\hnk_boot.exe. Needs Visual Studio with C++, CMake, Ninja, and SDL3's VC development
rem package unpacked in third_party\win-deps\sdl3.
setlocal
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do set "VS=%%i"
if not defined VS echo Visual Studio with C++ was not found. & exit /b 1
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0"
for /d %%d in (third_party\win-deps\sdl3\SDL3-*) do set "SDL=%%~fd\cmake"
if not defined SDL echo SDL3 was not found in third_party\win-deps\sdl3. & exit /b 1
cmake -S . -B build-window -G Ninja -DCMAKE_BUILD_TYPE=Release -DDREAM_RENDERER=ON -DDREAM_BUILD_TESTS=OFF -DDREAM_WERROR=OFF -DDREAM_NETPLAY=ON -DDREAM_RUNTIME_INTERPRETER=ON "-DSDL3_DIR=%SDL:\=/%" || exit /b 1
cmake --build build-window --target hnk_boot --parallel || exit /b 1
