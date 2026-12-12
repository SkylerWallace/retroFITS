param(
    [ValidateRange(1, 999)][int]$Candidate = 12,
    [switch]$Final,
    [string]$TestedHash
)
$ErrorActionPreference = 'Stop'
Push-Location (Split-Path $PSScriptRoot)
try {
    $version = '1.0.0'
    $candidateName = "$version-rc.$Candidate"
    if ($Final) {
        # Promote the tested binary without relinking it.
        $dll = Get-Item "build/releases/$candidateName/D3DCompiler_43.dll"
        if (!$TestedHash -or (Get-FileHash $dll.FullName).Hash -ne $TestedHash) {
            throw 'Supply -TestedHash with the SHA-256 of the verified DLL.'
        }
    } else {
        if (Test-Path "build/releases/$candidateName/D3DCompiler_43.dll") {
            throw "Candidate $candidateName already exists. Select a new -Candidate number."
        }
        # Remap dependency paths in Rust diagnostics, including user profiles with spaces.
        $cargoHome = $env:CARGO_HOME ?? (Join-Path $env:USERPROFILE '.cargo')
        $previous = $env:CARGO_ENCODED_RUSTFLAGS
        try {
            $env:CARGO_ENCODED_RUSTFLAGS = @(
                '-Ctarget-feature=+crt-static'
                "--remap-path-prefix=$cargoHome=retroFITS-build\.cargo"
            ) -join [char]31
            & .\Build.cmd
            if ($LASTEXITCODE) { throw 'Standalone build failed' }
        } finally {
            $env:CARGO_ENCODED_RUSTFLAGS = $previous
        }
        $dll = Get-Item build\D3DCompiler_43.dll
    }
    if ($dll.VersionInfo.ProductVersion -ne $version -or $dll.VersionInfo.FileVersion -ne $version) {
        throw 'Unexpected DLL version'
    }
    # Cargo diagnostics and PNG render metadata can both contain private paths.
    $bytes = [IO.File]::ReadAllBytes($dll.FullName)
    $binary = [Text.Encoding]::Latin1.GetString($bytes)
    foreach ($path in @($env:USERPROFILE, (Get-Location).Path)) {
        if (!$path) { continue }
        foreach ($encoding in @([Text.Encoding]::UTF8, [Text.Encoding]::Unicode)) {
            if ($binary.Contains([Text.Encoding]::Latin1.GetString($encoding.GetBytes($path)))) {
                throw 'Local path found in release DLL. Check build flags and PNG metadata.'
            }
        }
    }
    foreach ($character in 'Cloud','Barret','Tifa','Aerith','Yuffie') {
        $png = [IO.File]::ReadAllBytes((Get-Item "src/portraits/loveless/$character.png").FullName)
        if (!$binary.Contains([Text.Encoding]::Latin1.GetString($png))) {
            throw "Missing or outdated LOVELESS portrait for $character"
        }
    }
    $name = if ($Final) { $version } else { $candidateName }
    $folder = New-Item -Force -ItemType Directory "build/releases/$name"
    $archive = Join-Path $folder.FullName "retroFITS-$name.zip"
    $files = [ordered]@{
        'End/Binaries/Win64/D3DCompiler_43.dll' = $dll.FullName
        'Readme.txt' = (Get-Item docs/Install.txt).FullName
        'MeshCompatibility.LICENSE' = (Get-Item MeshCompatibility.LICENSE).FullName
    }
    $temp = "$archive.$([guid]::NewGuid()).tmp"
    $zip = [IO.Compression.ZipFile]::Open($temp, 'Create')
    try {
        foreach ($entry in $files.Keys) {
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $files[$entry], $entry)
        }
    } finally { $zip.Dispose() }
    $zip = [IO.Compression.ZipFile]::OpenRead($temp)
    try {
        if ($zip.Entries.Count -ne $files.Count) { throw 'Unexpected file count' }
        foreach ($entry in $files.Keys) {
            $stream = $zip.GetEntry($entry).Open()
            try { $hash = (Get-FileHash -InputStream $stream).Hash } finally { $stream.Dispose() }
            if ($hash -ne (Get-FileHash -LiteralPath $files[$entry]).Hash) { throw "Mismatch in $entry" }
        }
    } finally { $zip.Dispose() }
    Move-Item -LiteralPath $temp -Destination $archive -Force
    Copy-Item -LiteralPath $dll.FullName -Destination $folder.FullName
    Get-FileHash $archive,(Join-Path $folder.FullName $dll.Name) |
        ForEach-Object { "$($_.Hash)  $(Split-Path $_.Path -Leaf)" } |
        Tee-Object -FilePath (Join-Path $folder.FullName 'SHA256SUMS.txt')
} finally { Pop-Location }
