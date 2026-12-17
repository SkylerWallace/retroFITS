# Package the exact tested client. The standalone download uses the same DLL.
param([string]$Binary='build\D3DCompiler_43.dll',[string]$Archive='build\retroFITS-dual.zip')
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
Push-Location (Split-Path $PSScriptRoot)
try {
    $dll=Get-Item -LiteralPath $Binary
    $archive=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Archive)
    if (![Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($dll.FullName)).Contains("RF_StartDual"+[char]0)) {
        throw 'Expected a dual-mode retroFITS build'
    }
    # Explicit directories let Vortex recognize the game root.
    $folders = @('End/', 'End/Mods/', 'End/Mods/retroFITS/')
    $files = [ordered]@{
        'End/Mods/retroFITS/D3DCompiler_43.dll' = $dll.FullName
        'End/Mods/retroFITS/reFramework.json' = (Get-Item reFramework.json).FullName
        'End/Mods/retroFITS/rebirth_addr.LICENSE' = (Get-Item src/third_party/rebirth_addr/LICENSE).FullName
        'End/Mods/retroFITS/Readme.txt' = (Get-Item docs/Install.txt).FullName
        'End/Mods/retroFITS/MeshCompatibility.LICENSE' = (Get-Item MeshCompatibility.LICENSE).FullName
    }
    $temp = "$archive.$([guid]::NewGuid()).tmp"
    $zip = [IO.Compression.ZipFile]::Open($temp, 'Create')
    try {
        foreach ($folderName in $folders) { [void]$zip.CreateEntry($folderName) }
        foreach ($entry in $files.Keys) {
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $files[$entry], $entry)
        }
    } finally { $zip.Dispose() }
    $zip = [IO.Compression.ZipFile]::OpenRead($temp)
    try {
        if ($zip.Entries.Count -ne $files.Count + $folders.Count) { throw 'Unexpected file count' }
        foreach ($entry in $files.Keys) {
            $stream = $zip.GetEntry($entry).Open()
            try { $hash = (Get-FileHash -InputStream $stream).Hash } finally { $stream.Dispose() }
            if ($hash -ne (Get-FileHash -LiteralPath $files[$entry]).Hash) { throw "Mismatch in $entry" }
        }
    } finally { $zip.Dispose() }
    Move-Item -LiteralPath $temp -Destination $archive -Force
    Write-Host "Verified $archive"
} finally { Pop-Location }
