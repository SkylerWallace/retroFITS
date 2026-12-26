# Package the exact tested client. The standalone download uses the same DLL.
param([string]$Binary='build\D3DCompiler_43.dll',[string]$Archive='build\retroFITS-dual.zip')
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
Push-Location (Split-Path $PSScriptRoot)
try {
    $dll=Get-Item -LiteralPath $Binary
    $archive=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Archive)
    $imageText = [Text.Encoding]::Latin1.GetString([IO.File]::ReadAllBytes($dll.FullName))
    if (!$imageText.Contains("RF_StartDual"+[char]0)) { throw 'Expected a dual-mode retroFITS build' }
    foreach ($source in 'reFramework.json','MeshCompatibility.LICENSE',
             'src/third_party/nlohmann/LICENSE.MIT','src/third_party/rebirth_addr/LICENSE','src/third_party/reFramework/LICENSE') {
        $bytes = [IO.File]::ReadAllBytes((Get-Item -LiteralPath $source).FullName)
        if (!$bytes.Length -or !$imageText.Contains([Text.Encoding]::Latin1.GetString($bytes))) {
            throw "Missing or outdated embedded resource for $source"
        }
    }
    # Explicit directories let Vortex recognize the game root.
    $folders = @('End/', 'End/Mods/', 'End/Mods/retroFITS/')
    $files = [ordered]@{
        'End/Mods/retroFITS/D3DCompiler_43.dll' = $dll.FullName
    }
    $temp = "$archive.$([guid]::NewGuid()).tmp"
    $zip = [IO.Compression.ZipFile]::Open($temp, 'Create')
    try {
        # Keep the candidate and promoted ZIP byte-identical.
        foreach ($folderName in $folders) {
            $directory = $zip.CreateEntry($folderName)
            $directory.LastWriteTime = [DateTimeOffset]$dll.LastWriteTime
        }
        foreach ($entry in $files.Keys) {
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $files[$entry], $entry)
        }
    } finally { $zip.Dispose() }
    $zip = [IO.Compression.ZipFile]::OpenRead($temp)
    try {
        if ($zip.Entries.Count -ne $files.Count + $folders.Count) { throw 'Unexpected file count' }
        foreach ($name in $folders) {
            $folder = $zip.GetEntry($name)
            if (!$folder -or $folder.Length) { throw "Invalid ZIP directory $name" }
        }
        foreach ($entry in $files.Keys) {
            $stream = $zip.GetEntry($entry).Open()
            try { $hash = (Get-FileHash -InputStream $stream).Hash } finally { $stream.Dispose() }
            if ($hash -ne (Get-FileHash -LiteralPath $files[$entry]).Hash) { throw "Mismatch in $entry" }
        }
    } finally { $zip.Dispose() }
    Move-Item -LiteralPath $temp -Destination $archive -Force
    Write-Host "Verified $archive"
} finally { Pop-Location }
