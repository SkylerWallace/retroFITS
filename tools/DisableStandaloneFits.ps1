# Run with -GameRoot pointing to the folder containing End. Preview by default.
[CmdletBinding(SupportsShouldProcess)]
param(
    [Parameter(Mandatory)][string]$GameRoot,
    [switch]$Disable
)

$ErrorActionPreference = 'Stop'
$bin = Join-Path $GameRoot 'End\Binaries\Win64'
if (!(Test-Path -LiteralPath (Join-Path $bin 'ff7rebirth_.exe') -PathType Leaf)) {
    throw 'Choose the Rebirth game folder containing End.'
}
if ($Disable -and (Get-Process -Name ff7rebirth_ -ErrorAction SilentlyContinue)) {
    throw 'Close Rebirth before disabling standalone retroFITS.'
}

# Only the published 1.2.0 release under a supported alternate import name.
$release = '64646BBB2928BCCCC75D1E68F8905BA9F2FB14982F84FA632C65B6FAD14E3CE9'
$found = 0
foreach ($name in 'd3d9.dll','d3d11.dll','dxgi.dll','dsound.dll','winmm.dll','xinput1_3.dll','hid.dll','dwmapi.dll') {
    $path = Join-Path $bin $name
    if (!(Test-Path -LiteralPath $path -PathType Leaf)) { continue }
    $file = Get-Item -LiteralPath $path -Force
    if ($file.Attributes -band [IO.FileAttributes]::ReparsePoint) { continue }
    if ($file.Length -ne 17282048 -or (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $release) { continue }
    $found++
    if (!$Disable) {
        Write-Output "Found retroFITS 1.2.0 at $path. Run again with -Disable to rename it."
        continue
    }
    $backup = "$name.retroFITS-1.2.0.disabled"
    if (Test-Path -LiteralPath (Join-Path $bin $backup)) { throw "Backup already exists at $bin\$backup" }
    if ($PSCmdlet.ShouldProcess($path, "Rename to $backup")) {
        Rename-Item -LiteralPath $path -NewName $backup
        Write-Output "Disabled $name. To undo, close the game and rename $backup back to $name."
    }
}
if (!$found) { Write-Output 'No matching standalone retroFITS 1.2.0 proxy found.' }
