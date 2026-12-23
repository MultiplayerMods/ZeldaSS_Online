# Packages the built module of a variant (<dist>\Emulator) for Atmosphere,
# into <dist>\Atmosphere.
param(
    [Parameter(Mandatory)][string]$Dist,
    [string]$GameNpdm = (Join-Path $PSScriptRoot '..\GameCode\main.npdm')
)
$ErrorActionPreference = 'Stop'
$titleId = '01002DA013484000'
$expectedHash = 'BA28175EF0D74CE82B160A1AD1F429CDAC4335ED2E436648DD5028BA3991F5BB'
if ((Get-FileHash -LiteralPath $GameNpdm -Algorithm SHA256).Hash -ne $expectedHash) {
    throw 'Expected the original Skyward Sword HD 1.0.1 main.npdm.'
}

$source = [IO.File]::ReadAllBytes($GameNpdm)
[byte[]]$output = [byte[]]::new($source.Length + 4)
$source.CopyTo($output, 0)

function Read-Word([int]$Offset) {
    [BitConverter]::ToUInt32($source, $Offset)
}
function Write-Word([int]$Offset, [uint32]$Value) {
    [BitConverter]::GetBytes($Value).CopyTo($output, $Offset)
}

$aciOffset = Read-Word 0x70
$aciSize = Read-Word 0x74
$acidOffset = Read-Word 0x78
$acidSize = Read-Word 0x7c

# Both capability lists are last in their respective blocks in this revision.
# The ACID block has alignment padding before ACI0. Only ACI0 extends the file.
function Add-ModCapabilities([int]$Block, [int]$BlockSize, [int]$CapabilityFields, [int]$Limit) {
    $capabilities = $Block + (Read-Word ($Block + $CapabilityFields))
    $sizeField = $Block + $CapabilityFields + 4
    $capSize = Read-Word $sizeField
    $end = $capabilities + $capSize
    if ($end -ne $Block + $BlockSize -or $end + 4 -gt $Limit) {
        throw 'Unexpected kernel capability table layout.'
    }

    $groupThree = $capabilities + 16
    $mask = Read-Word $groupThree
    if (($mask -shr 29) -ne 3 -or ($mask -band 0x1f) -ne 0xf) {
        throw 'Missing system call capability group 3.'
    }

    # libnx can unmap transfer memory when closing a keyboard applet.
    Write-Word $groupThree ($mask -bor (1 -shl (5 + 0x52 - 3 * 24)))

    # Exlaunch maps and unmaps its writable aliases in the current process.
    $groupFour = (([uint32]4 -shl 29) -bor 0xf)
    foreach ($svc in @(0x74, 0x75)) {
        $groupFour = $groupFour -bor (1 -shl (5 + $svc - 4 * 24))
    }
    [Array]::Copy($source, $groupThree + 4, $output, $groupThree + 8, $end - $groupThree - 4)
    Write-Word ($groupThree + 4) $groupFour
    Write-Word $sizeField ($capSize + 4)
}

Add-ModCapabilities $acidOffset $acidSize 0x230 $aciOffset
Add-ModCapabilities $aciOffset $aciSize 0x30 $output.Length
Write-Word 0x74 ($aciSize + 4)
Write-Word 0x7c ($acidSize + 4)
Write-Word ($acidOffset + 0x204) ((Read-Word ($acidOffset + 0x204)) + 4)

$module = Join-Path $Dist 'Emulator\ZeldaSS_Online\exefs\subsdk9'
$target = Join-Path $Dist "Atmosphere\atmosphere\contents\$titleId\exefs"
if (!(Test-Path -LiteralPath $module -PathType Leaf)) { throw 'Run build.ps1 first.' }
New-Item -ItemType Directory -Path $target -Force | Out-Null
[IO.File]::WriteAllBytes((Join-Path $target 'main.npdm'), $output)
Copy-Item -LiteralPath $module -Destination (Join-Path $target 'subsdk9')
$licenses = Join-Path $Dist 'Atmosphere\licenses'
if (Test-Path -LiteralPath $licenses) { Remove-Item -LiteralPath $licenses -Recurse -Force }
Copy-Item -LiteralPath (Join-Path $Dist 'Emulator\licenses') -Destination $licenses -Recurse
Write-Output $target
