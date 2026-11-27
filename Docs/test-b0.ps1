param()
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$out = Join-Path $root '.graphify-build/b0-tests'
New-Item -ItemType Directory -Path $out -Force | Out-Null
$source = Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/coop_session.cpp') -Raw
# Replace only engine includes; keep every function and the actual Winsock include.
$source = [regex]::Replace($source, '(?m)^#include "[^"]+"\r?\n', '')
$shim = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'tests/b0-shim.h') -Raw
$cases = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'tests/b0-cases.cpp') -Raw
$utf8 = New-Object System.Text.UTF8Encoding $false
[IO.File]::WriteAllText((Join-Path $out 'b0.cpp'), $shim + "`r`n" + $source + "`r`n" + $cases, $utf8)
$identity = Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/coop_identity.cpp') -Raw
[IO.File]::WriteAllText((Join-Path $out 'b0-identity-source.h'), $identity.Replace('#include "stdafx.h"', ''), $utf8)
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b0-identity-file.cpp') -Destination $out
$commands = @'
@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x64 >nul
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b0-identity-file.cpp /Fe:b0-identity-file.exe
if errorlevel 1 exit /b 1
b0-identity-file.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /D_CRT_SECURE_NO_WARNINGS /I"..\..\Engine\xray-monolith\src\xrGame" b0.cpp /Fe:b0-tests.exe /link ws2_32.lib
if errorlevel 1 exit /b 1
b0-tests.exe 2>&1
exit /b %ERRORLEVEL%
'@
[IO.File]::WriteAllText((Join-Path $out 'run.cmd'), $commands, [Text.Encoding]::ASCII)
Push-Location $out
try {
    & cmd.exe /c run.cmd 2>&1 | Tee-Object -FilePath (Join-Path $PSScriptRoot 'b0-tests-last.txt')
    $result = $LASTEXITCODE
} finally { Pop-Location }
exit $result

