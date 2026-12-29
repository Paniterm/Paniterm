# Launch the newest local Windows mcpp build without rebuilding.
$ErrorActionPreference = 'Stop'
$arch = switch ([System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture) {
    'X64'   { 'x86_64' }
    'Arm64' { 'aarch64' }
    default { throw 'Unsupported Windows architecture.' }
}

$latest = Get-ChildItem -LiteralPath "$PSScriptRoot/target" -Directory -Filter "$arch-windows-*" -ErrorAction SilentlyContinue |
    ForEach-Object { Get-ChildItem -LiteralPath $_.FullName -Directory } |
    ForEach-Object { Get-Item -LiteralPath "$($_.FullName)/bin/paniterm.exe" -ErrorAction SilentlyContinue } |
    Where-Object { -not $_.PSIsContainer } |
    Sort-Object -Property LastWriteTimeUtc -Descending |
    Select-Object -First 1

if (-not $latest) {
    throw "No local Paniterm build found. Run 'mcpp build' in $PSScriptRoot first."
}

& $latest.FullName @args
exit $LASTEXITCODE
