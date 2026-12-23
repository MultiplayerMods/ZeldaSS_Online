# Builds the mod into dist\<game version>: Emulator, Recomp and Atmosphere.
param(
    [string]$DevkitPro = 'C:\devkitPro',
    [ValidateRange(1,64)][int]$Jobs = 4,
    [string]$GameMain = (Join-Path $PSScriptRoot '..\GameCode\main')
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'find-modrelay.ps1')
$sdk = Join-Path (Find-ModRelay) 'backends\switch'
$modProfile = [IO.File]::ReadAllText((Join-Path $PSScriptRoot '..\mod.json')) | ConvertFrom-Json
$dist = Join-Path $PSScriptRoot "dist\$($modProfile.gameVersion)"
# Each build starts from an empty folder.
if (Test-Path -LiteralPath $dist) { Remove-Item -LiteralPath $dist -Recurse -Force }
& (Join-Path $sdk 'check-main.ps1') -Path $GameMain -BuildId '5441af3c89f97e1d25a8ccf14c742bf82336d8a8000000000000000000000000'
& (Join-Path $sdk 'make.ps1') -ModDir $PSScriptRoot -DevkitPro $DevkitPro -Jobs $Jobs -Dist $dist
& (Join-Path $PSScriptRoot 'verify.ps1') -DevkitPro $DevkitPro -Dist $dist
& (Join-Path $sdk 'recomp.ps1') -ModDir $PSScriptRoot -Name 'ZeldaSS_Online' -GameMain $GameMain `
    -DevkitPro $DevkitPro -Jobs $Jobs -Dist $dist
& (Join-Path $PSScriptRoot 'package-atmosphere.ps1') -Dist $dist
