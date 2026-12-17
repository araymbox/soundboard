# Fetch the pinned third-party Arduino libraries into firmware/libraries/ and apply the local patches
# from firmware/patches/ (ADR-039). The libraries are not part of the repo (size, licences stay upstream).
#
# Usage (repo root):  .\tools\setup_libs.ps1            # skips libraries that are already there
#                     .\tools\setup_libs.ps1 -Force     # delete and re-create firmware/libraries/
# Needs: arduino-cli in PATH (downloads from the official Arduino library index), git (for git apply),
#        Windows tar.exe (unzip).
param([switch]$Force, [string]$Dest = '')   # -Dest: other target folder (test a fresh setup)
$ErrorActionPreference = 'Stop'

$root = Split-Path $PSScriptRoot -Parent
$libs = if ($Dest) { $Dest } else { Join-Path $root 'firmware\libraries' }
$patches = Join-Path $root 'firmware\patches'

# folder name in firmware/libraries -> Arduino library index name @ version
$pinned = [ordered]@{
    'lvgl'                    = 'lvgl@9.5.0'
    'ESP32-audioI2S'          = 'ESP32-audioI2S-master@3.0.13'   # index name of schreibfaul1/ESP32-audioI2S
    'GFX_Library_for_Arduino' = 'GFX Library for Arduino@1.6.5'
    'TAMC_GT911'              = 'TAMC_GT911@1.0.2'
    'ArduinoJson'             = 'ArduinoJson@7.4.3'
}

if ($Force -and (Test-Path $libs)) { Remove-Item -Recurse -Force $libs }
New-Item -ItemType Directory -Force $libs | Out-Null

$dataDir = (arduino-cli config get directories.data --format json) -join '' | ConvertFrom-Json   # plain output has a trailing empty line
$staging = Join-Path $dataDir 'staging\libraries'
$tar = Join-Path $env:SystemRoot 'System32\tar.exe'

foreach ($dir in $pinned.Keys) {
    $dest = Join-Path $libs $dir
    if (Test-Path $dest) { Write-Output "skip  $dir (exists)"; continue }
    $spec = $pinned[$dir]
    Write-Output "fetch $spec"
    arduino-cli lib download $spec | Out-Null
    if ($LASTEXITCODE) { throw "arduino-cli lib download '$spec' failed" }
    $name, $ver = $spec -split '@'
    $zip = Get-ChildItem $staging -Filter "*$ver*.zip" |
        Where-Object { $_.Name -like (($name -replace '[ _-]', '?') + '*') } |   # index zips use _ for space and -
        Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty FullName
    if (-not $zip) { throw "downloaded archive for '$spec' not found in $staging" }
    $tmp = Join-Path $libs "_unpack_$dir"
    New-Item -ItemType Directory -Force $tmp | Out-Null
    & $tar -xf $zip -C $tmp
    $top = Get-ChildItem $tmp -Directory | Select-Object -First 1
    Move-Item $top.FullName $dest
    Remove-Item -Recurse -Force $tmp

    $patch = Join-Path $patches "$dir.patch"
    if (Test-Path $patch) {
        $env:GIT_CEILING_DIRECTORIES = $libs   # treat the library as a plain folder, not part of this repo
        git -C $dest apply --whitespace=nowarn --ignore-whitespace $patch
        if ($LASTEXITCODE) { throw "patch failed: $patch" }
        Write-Output "      patched with $dir.patch"
    }
    if ($dir -eq 'lvgl') {
        Copy-Item (Join-Path $patches 'lv_conf.h') (Join-Path $dest 'src\lv_conf.h') -Force
        Write-Output "      lv_conf.h installed"
    }
}
Write-Output "done: $libs"
