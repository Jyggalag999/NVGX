@echo off
rem builds out\nightsky.exe; needs the D3DX NuGet package the solution uses
call "%ProgramFiles(x86)%\Microsoft Visual Studio\2019\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul
set PKG=F:\FNV DLL projects\NVR REPO\packages\Microsoft.DXSDK.D3DX.9.29.952.8\build\native
cd /d "%~dp0"
if not exist out mkdir out
cl /nologo /EHsc /O2 /I "%PKG%\include" nightsky.cpp /Fo:out\ /Fe:out\nightsky.exe /link /LIBPATH:"%PKG%\release\lib\x86" d3d9.lib d3dx9.lib user32.lib
copy /y "%PKG%\release\bin\x86\*.dll" out >nul
