<#
.SYNOPSIS
    Compile File Explorer Pro (Release x64) et genere FileExplorerPro-Setup-x64.msi.

.DESCRIPTION
    Prerequis : Visual Studio 2022 (MSVC), CMake >= 3.20 et WiX Toolset v3
    (candle.exe / light.exe sur le PATH, ex. via `choco install wixtoolset`).

    Etapes :
      1. cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -A x64
      2. cmake --build build --config Release
      3. ctest --test-dir build -C Release --output-on-failure
      4. copie de FileExplorerPro.exe dans installer\files\
      5. candle + light -> FileExplorerPro-Setup-x64.msi
#>
[CmdletBinding()]
param(
    [string]$Configuration = 'Release'
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

Write-Host '==> Configuration CMake'
cmake -S . -B build -G 'Visual Studio 17 2022' -A x64 -DCMAKE_BUILD_TYPE=$Configuration -DFEP_BUILD_UI=ON -DFEP_BUILD_TESTS=ON
if ($LASTEXITCODE -ne 0) { throw 'Echec de la configuration CMake' }

Write-Host '==> Compilation'
cmake --build build --config $Configuration
if ($LASTEXITCODE -ne 0) { throw 'Echec de la compilation' }

Write-Host '==> Tests'
ctest --test-dir build -C $Configuration --output-on-failure
if ($LASTEXITCODE -ne 0) { throw 'Echec des tests' }

Write-Host '==> Preparation du payload installateur'
New-Item -ItemType Directory -Force installer/files | Out-Null
$exe = Get-ChildItem build -Filter FileExplorerPro.exe -Recurse | Select-Object -First 1
if (-not $exe) { throw 'FileExplorerPro.exe introuvable dans build/' }
Copy-Item $exe.FullName installer/files/ -Force

Write-Host '==> Generation du MSI (WiX Toolset v3)'
New-Item -ItemType Directory -Force build/wix | Out-Null
candle installer/Product.wxs -out build/wix/
if ($LASTEXITCODE -ne 0) { throw 'Echec de candle' }
light build/wix/Product.wixobj -out FileExplorerPro-Setup-x64.msi
if ($LASTEXITCODE -ne 0) { throw 'Echec de light' }

Write-Host "==> MSI genere : $root\FileExplorerPro-Setup-x64.msi"
