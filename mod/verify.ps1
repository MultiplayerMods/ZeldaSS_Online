param(
    [string]$DevkitPro = 'C:\devkitPro',
    [string]$Dist = (Join-Path $PSScriptRoot 'dist'),
    [string]$BuildDir = 'build'
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'find-modrelay.ps1')
& (Join-Path (Join-Path (Find-ModRelay) 'backends\switch') 'verify.ps1') -ModDir $PSScriptRoot -Name 'ZeldaSS_Online' -DevkitPro $DevkitPro `
    -ProgramId '01002DA013484000' -InputBuildId '5441af3c89f97e1d25a8ccf14c742bf82336d8a8000000000000000000000000' `
    -Dist $Dist -BuildDir $BuildDir
