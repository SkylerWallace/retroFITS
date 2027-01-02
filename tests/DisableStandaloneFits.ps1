param([Parameter(Mandatory)][string]$ReleaseDll)
$ErrorActionPreference = 'Stop'
$tool = Join-Path $PSScriptRoot '..\tools\DisableStandaloneFits.ps1'
$root = Join-Path $PSScriptRoot ("..\build\StandaloneTest-" + [guid]::NewGuid())
$bin = New-Item -ItemType Directory -Path "$root\End\Binaries\Win64" -Force
$proxy = "$bin\d3d9.dll"
$backup = "$proxy.retroFITS-1.2.0.disabled"
New-Item -ItemType File -Path "$bin\ff7rebirth_.exe" | Out-Null
Copy-Item -LiteralPath $ReleaseDll -Destination $proxy
Copy-Item -LiteralPath $ReleaseDll -Destination "$bin\D3DCompiler_43.dll"
Copy-Item -LiteralPath $ReleaseDll -Destination "$bin\dxgi.dll"
$stream = [IO.File]::OpenWrite("$bin\dxgi.dll")
try { $stream.WriteByte(0) } finally { $stream.Dispose() }
& $tool -GameRoot $root
if (!(Test-Path -LiteralPath $proxy)) { throw 'Preview modified a file' }
& $tool -GameRoot $root -Disable
if ((Test-Path -LiteralPath $proxy) -or !(Test-Path -LiteralPath $backup)) { throw 'Rename failed' }
if (!(Test-Path "$bin\dxgi.dll") -or !(Test-Path "$bin\D3DCompiler_43.dll")) { throw 'Wrong target' }
if ((Get-FileHash $backup).Hash -ne (Get-FileHash $ReleaseDll).Hash) { throw 'Backup changed' }
Copy-Item -LiteralPath $ReleaseDll -Destination $proxy
try {
    & $tool -GameRoot $root -Disable
    throw 'Expected backup collision'
} catch {
    if ($_.Exception.Message -notlike 'Backup already exists*') { throw }
}
Write-Output 'Preview, release match, exclusions, and backup collision passed.'
