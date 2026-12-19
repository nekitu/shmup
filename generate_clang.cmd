@echo off

if "%VSWHERE%"=="" set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"

set "GENERATOR=Visual Studio 17 2022"

for /f "usebackq tokens=1 delims=." %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.Component.MSBuild -property installationVersion`) do (
	if %%i EQU 18 set "GENERATOR=Visual Studio 18 2026"
)

mkdir build_clang
cd ./build_clang
cmake -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -G "%GENERATOR%" -T ClangCL -DOpenGL_GL_PREFERENCE=GLVND ../
cd ..