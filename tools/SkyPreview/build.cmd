@echo off
rem builds preview.exe next to this file; needs the D3DX NuGet package the solution uses
call "%ProgramFiles(x86)%\Microsoft Visual Studio\2019\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul
if not defined PKG set PKG=%~dp0..\..\packages\Microsoft.DXSDK.D3DX.9.29.952.8\build\native
cd /d "%~dp0"
if not exist out mkdir out
cl /nologo /EHsc /O2 /I "%PKG%\include" preview.cpp /Fo:out\ /Fe:out\preview.exe /link /LIBPATH:"%PKG%\release\lib\x86" d3d9.lib d3dx9.lib user32.lib
copy /y "%PKG%\release\bin\x86\*.dll" out >nul
