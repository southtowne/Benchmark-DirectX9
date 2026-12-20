@echo off
setlocal
cd /d "%~dp0"

set "NAME=andrew_d3d9HumanBench"
set "OUT=x64\Release"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "MSBUILD="

if exist "%VSWHERE%" for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find MSBuild\**\Bin\MSBuild.exe`) do set "MSBUILD=%%i"
if not defined MSBUILD goto zig

"%MSBUILD%" "%NAME%.sln" /m /nologo /v:minimal /p:Configuration=Release /p:Platform=x64
if errorlevel 1 goto failed
goto done

:zig
set "ZIGNAME=zig-x86_64-windows-0.14.1"
set "ZIGHASH=554f5378228923ffd558eac35e21af020c73789d87afeabf4bfd16f2e6feed2c"
set "ZIG=.tools\%ZIGNAME%\zig.exe"
set "ZIG_GLOBAL_CACHE_DIR=%CD%\.tools\cache"
set "ZIG_LOCAL_CACHE_DIR=%CD%\.tools\cache"
if exist "%ZIG%" goto compile

echo Visual Studio C++ tools not found. Downloading the Zig compiler to .tools...
if not exist .tools mkdir .tools
curl.exe -fL -o ".tools\zig.zip" "https://ziglang.org/download/0.14.1/%ZIGNAME%.zip"
if errorlevel 1 goto failed
certutil -hashfile ".tools\zig.zip" SHA256 | findstr /i /x "%ZIGHASH%" >nul
if errorlevel 1 (
	echo Checksum mismatch, deleting the download.
	del ".tools\zig.zip"
	goto failed
)
"%SystemRoot%\System32\tar.exe" -xf ".tools\zig.zip" -C .tools
if errorlevel 1 goto failed
del ".tools\zig.zip"

:compile
if not exist "%OUT%" mkdir "%OUT%"
"%ZIG%" c++ -target x86_64-windows-gnu -std=c++17 -O2 -s -DUNICODE -D_UNICODE -DNDEBUG -Wno-unknown-pragmas "%NAME%\%NAME%.cpp" "%NAME%\%NAME%.rc" -o "%OUT%\%NAME%.exe" -Wl,--subsystem,console -ld3d9 -luser32 -lgdi32 -lwinmm
if errorlevel 1 goto failed

:done
echo.
echo Built %CD%\%OUT%\%NAME%.exe
pause
exit /b 0

:failed
echo.
echo Build failed.
pause
exit /b 1