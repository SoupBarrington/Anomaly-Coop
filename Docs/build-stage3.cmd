@echo off
rem Incremental build of the CURRENT tree, including slice-a stage 3.
rem Does not copy output into any game installation.
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x64
if errorlevel 1 exit /b 1
"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\MSBuild.exe" ^
  "%~dp0..\Engine\xray-monolith\src\engine-vs2022.sln" ^
  /m /t:Build /p:Configuration=DX11-AVX /p:Platform=x64 /p:PlatformToolset=v143 ^
  /p:WindowsTargetPlatformVersion=10.0.26100.0 /v:m ^
  /fl /flp:"logfile=%~dp0..\Engine\xray-monolith\_build\stage3-build.log;verbosity=minimal"
exit /b %ERRORLEVEL%

