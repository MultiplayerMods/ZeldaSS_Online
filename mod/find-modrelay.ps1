# ModRelay for this mod (dot-source this file): MODRELAY_SDK, else a ModRelay
# folder beside this repository or one of its parents. Sets $env:MODRELAY_SDK
# for make, as an MSYS2 path.
function Find-ModRelay {
    $sdk = $env:MODRELAY_SDK
    # Already set for make by an earlier call: /c/... back to C:\...
    if ($sdk -match '^/([a-zA-Z])/(.*)$') { $sdk = $Matches[1] + ':\' + $Matches[2].Replace('/', '\') }
    if (-not $sdk) {
        $dir = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
        while ($dir) {
            $candidate = Join-Path $dir 'ModRelay'
            if (Test-Path -LiteralPath (Join-Path $candidate 'include\modrelay') -PathType Container) { $sdk = $candidate; break }
            $dir = Split-Path -Parent $dir
        }
    }
    if (-not $sdk -or -not (Test-Path -LiteralPath $sdk -PathType Container)) {
        throw 'ModRelay introuvable : clonez-le a cote de ce depot ou indiquez-le dans MODRELAY_SDK.'
    }
    $full = [IO.Path]::GetFullPath($sdk)
    if ($full -match '^([a-zA-Z]):\\(.*)$') {
        $env:MODRELAY_SDK = '/' + $Matches[1].ToLowerInvariant() + '/' + $Matches[2].Replace('\', '/')
    }
    return $full
}
