<#
.SYNOPSIS
    Build and package Rowseed for Windows using Qt 6 (MSVC or MinGW).
.EXAMPLE
    .\scripts\build-windows.ps1 -QtBin "C:\Qt\6.12.1\msvc2022_64\bin"
#>
param(
    [string]$QtBin = "",
    [string]$BuildDir = ""
)

$ErrorActionPreference = "Stop"

$RootDir = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
if (-not $BuildDir) {
    $BuildDir = Join-Path $RootDir "build\windows"
}

if ($QtBin) {
    $env:PATH = "$QtBin;$env:PATH"
}

$Qmake = (Get-Command qmake -ErrorAction Stop).Source
$Windeployqt = Join-Path (Split-Path $Qmake -Parent) "windeployqt.exe"

$MakeTool = $null
if (Get-Command jom -ErrorAction SilentlyContinue) {
    $MakeTool = "jom"
} elseif (Get-Command nmake -ErrorAction SilentlyContinue) {
    $MakeTool = "nmake"
} elseif (Get-Command mingw32-make -ErrorAction SilentlyContinue) {
    $MakeTool = "mingw32-make"
} else {
    throw "No build tool found (jom, nmake, or mingw32-make). Open a Qt / Visual Studio Developer PowerShell."
}

New-Item -ItemType Directory -Force -Path $BuildDir | Out-Null
Push-Location $BuildDir
try {
    & $Qmake (Join-Path $RootDir "Rowseed.pro") "CONFIG+=release"
    if ($LASTEXITCODE -ne 0) { throw "qmake failed" }

    if ($MakeTool -eq "mingw32-make") {
        & $MakeTool -j $env:NUMBER_OF_PROCESSORS
    } else {
        & $MakeTool
    }
    if ($LASTEXITCODE -ne 0) { throw "$MakeTool failed" }

    $Exe = Join-Path $BuildDir "release\Rowseed.exe"
    if (-not (Test-Path $Exe)) {
        $Exe = Join-Path $BuildDir "Rowseed.exe"
    }
    if (-not (Test-Path $Exe)) {
        throw "Could not locate built Rowseed.exe"
    }

    $DistDir = Join-Path $BuildDir "dist"
    New-Item -ItemType Directory -Force -Path $DistDir | Out-Null
    Copy-Item $Exe (Join-Path $DistDir "Rowseed.exe") -Force

    & cargo build --locked --release --manifest-path "$RootDir\tools\mcp\Cargo.toml" --target-dir "$RootDir\tools\mcp\target"
    if ($LASTEXITCODE -ne 0) { throw "Native MCP build failed" }
    Copy-Item "$RootDir\tools\mcp\target\release\rowseed-mcp.exe" $DistDir -Force

    if (Test-Path $Windeployqt) {
        & $Windeployqt --release (Join-Path $DistDir "Rowseed.exe")
        if ($LASTEXITCODE -ne 0) { throw "windeployqt failed" }
    }

    Write-Host "Built Windows package: $DistDir\Rowseed.exe"
}
finally {
    Pop-Location
}
