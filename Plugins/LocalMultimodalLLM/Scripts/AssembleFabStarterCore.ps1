param(
    [Parameter(Mandatory = $true)]
    [string]$OutputDirectory,

    [Parameter()]
    [string]$ProjectRoot,

    [Parameter()]
    [string]$VersionLabel,

    # Retain the model-bearing extracted tree only for a specific compile/debug
    # task. The validated ZIP is the canonical release, not a permanent stage.
    [switch]$KeepStaging,

    [ValidateSet("5.8", "5.9")]
    [string]$EngineVersion
)

$ErrorActionPreference = "Stop"
if ([string]::IsNullOrWhiteSpace($ProjectRoot)) {
    $ProjectRoot = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $PSScriptRoot))
}
$source = (Resolve-Path -LiteralPath $ProjectRoot).Path
$descriptor = Get-Content -LiteralPath (Join-Path $source 'Plugins/LocalMultimodalLLM/LocalMultimodalLLM.uplugin') -Raw | ConvertFrom-Json
if (-not $EngineVersion) { $EngineVersion = ([version]$descriptor.EngineVersion).ToString(2) }
if ([string]::IsNullOrWhiteSpace($VersionLabel)) {
    $VersionLabel = "$($descriptor.VersionName)-UE$EngineVersion"
} elseif ($VersionLabel -match 'UE(\d+\.\d+)' -and $Matches[1] -ne $EngineVersion) {
    throw "VersionLabel disagrees with target engine $EngineVersion"
}
$output = [IO.Path]::GetFullPath($OutputDirectory)
$pluginDestination = Join-Path $output "LocalMultimodalLLM"
$zipPath = Join-Path $output "LocalMultimodalLLM-$VersionLabel-Fab-Starter-Core-Win64.zip"
$zipHashPath = "$zipPath.sha256"
$submissionNotes = Join-Path $output "FAB_SUBMISSION_README.md"
. (Join-Path $PSScriptRoot 'MaintainerStorage.ps1')
Assert-MaintainerStorageBudget -Workspace $source -OutputPath $output -RequiredAdditionalBytes 8GB

foreach ($path in @($pluginDestination, $zipPath, $zipHashPath, $submissionNotes)) {
    if (Test-Path -LiteralPath $path) {
        throw "Fab output already exists; remove it or choose a new directory: $path"
    }
}
New-Item -ItemType Directory -Force -Path $output | Out-Null

& powershell.exe -NoProfile -ExecutionPolicy Bypass -File `
    (Join-Path $source "Plugins/LocalMultimodalLLM/Scripts/PreparePluginRelease.ps1") `
    -PluginPath (Join-Path $source "Plugins/LocalMultimodalLLM") `
    -OutputPath $pluginDestination -Profile Fab -EngineVersion $EngineVersion
if ($LASTEXITCODE -ne 0) { throw "Core plug-in preparation failed" }

$files = @(
    "Models/Gemma4E2B/gemma-4-e2b-it-qat.localllm.json",
    "Models/Gemma4E2B/gemma-4-E2B-it-qat-UD-Q4_K_XL.gguf",
    "Models/sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8/encoder.int8.onnx",
    "Models/sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8/decoder.int8.onnx",
    "Models/sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8/joiner.int8.onnx",
    "Models/sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8/tokens.txt",
    "Models/sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8/bpe.vocab",
    "Models/PocketTTS/english_18m_refl_2026-10/model.safetensors",
    "Models/PocketTTS/english_18m_refl_2026-10/tokenizer.model"
)
foreach ($relative in $files) {
    $sourceFile = Join-Path $source $relative.Replace("/", [IO.Path]::DirectorySeparatorChar)
    if (-not (Test-Path -LiteralPath $sourceFile -PathType Leaf)) {
        throw "Missing approved Starter source file: $relative"
    }
    $destinationFile = Join-Path $pluginDestination $relative.Replace("/", [IO.Path]::DirectorySeparatorChar)
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $destinationFile) | Out-Null
    Copy-Item -LiteralPath $sourceFile -Destination $destinationFile
}
& powershell.exe -NoProfile -ExecutionPolicy Bypass -File `
    (Join-Path $source "Plugins/LocalMultimodalLLM/Scripts/GenerateFabStarterChecksums.ps1") `
    -PluginPath $pluginDestination
if ($LASTEXITCODE -ne 0) { throw "Fab checksum generation failed" }

& powershell.exe -NoProfile -ExecutionPolicy Bypass -File `
    (Join-Path $source "Plugins/LocalMultimodalLLM/Scripts/ValidateFabStarterCore.ps1") `
    -PluginPath $pluginDestination -EngineVersion $EngineVersion
if ($LASTEXITCODE -ne 0) { throw "Fab Starter Core validation failed" }

Add-Type -AssemblyName System.IO.Compression.FileSystem
Add-Type -AssemblyName System.IO.Compression
$zipStream = [IO.File]::Open($zipPath, [IO.FileMode]::CreateNew)
$archive = [IO.Compression.ZipArchive]::new($zipStream, [IO.Compression.ZipArchiveMode]::Create, $false)
try {
    foreach ($file in Get-ChildItem -LiteralPath $pluginDestination -File -Recurse | Sort-Object FullName) {
        $relative = $file.FullName.Substring($pluginDestination.Length + 1).Replace("\", "/")
        $entry = $archive.CreateEntry("LocalMultimodalLLM/$relative", [IO.Compression.CompressionLevel]::NoCompression)
        $entry.LastWriteTime = $file.LastWriteTime
        $input = [IO.File]::OpenRead($file.FullName)
        $outputStream = $entry.Open()
        try { $input.CopyTo($outputStream) } finally { $outputStream.Dispose(); $input.Dispose() }
    }
} finally {
    $archive.Dispose()
    $zipStream.Dispose()
}

$zipHash = (Get-FileHash -LiteralPath $zipPath -Algorithm SHA256).Hash.ToLowerInvariant()
[IO.File]::WriteAllText($zipHashPath, "$zipHash  $([IO.Path]::GetFileName($zipPath))`r`n", [Text.Encoding]::ASCII)

$archive = [IO.Compression.ZipFile]::OpenRead($zipPath)
try {
    $stagedFiles = @(Get-ChildItem -LiteralPath $pluginDestination -File -Recurse)
    if ($archive.Entries.Count -ne $stagedFiles.Count) { throw 'Fab ZIP file count does not match its stage' }
    if (-not ($archive.Entries | Where-Object {
        $_.FullName.Replace("\", "/") -eq "LocalMultimodalLLM/LocalMultimodalLLM.uplugin"
    })) {
        throw "Fab ZIP does not contain the required single top-level plug-in folder"
    }
    # Verify every archived byte before removing the extracted staging copy.
    foreach ($file in $stagedFiles) {
        $name = 'LocalMultimodalLLM/' + $file.FullName.Substring($pluginDestination.Length + 1).Replace('\', '/')
        $entry = $archive.GetEntry($name)
        if (-not $entry -or $entry.Length -ne $file.Length) { throw "Fab ZIP entry missing/incomplete: $name" }
        $stream = $entry.Open()
        $sha = [Security.Cryptography.SHA256]::Create()
        try { $actual = ([BitConverter]::ToString($sha.ComputeHash($stream))).Replace('-', '') }
        finally { $sha.Dispose(); $stream.Dispose() }
        if ($actual -ne (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash) {
            throw "Fab ZIP entry checksum mismatch: $name"
        }
    }
} finally {
    $archive.Dispose()
}

$zipBytes = (Get-Item -LiteralPath $zipPath).Length
$notes = @"
# Fab submission artifact

- File: $([IO.Path]::GetFileName($zipPath))
- Size: $([Math]::Round($zipBytes / 1GB, 2)) GiB
- SHA-256: $zipHash
- Layout: one top-level LocalMultimodalLLM/ plug-in folder
- Profile: UE $EngineVersion Win64 Starter Core (CPU + Vulkan, Gemma, Parakeet, Pocket TTS)
- CUDA: not included; publish the NVIDIA accelerator separately

Upload this ZIP directly to the matching engine version in Fab.
Preserve this hash alongside the uploaded artifact.
"@
[IO.File]::WriteAllText($submissionNotes, $notes, [Text.UTF8Encoding]::new($false))

if (-not $KeepStaging) {
    # This is the exact new tree created above, never a user-supplied source or
    # an older release. Check its resolved boundary immediately before removal.
    $resolvedStage = (Resolve-Path -LiteralPath $pluginDestination).Path
    $expectedStage = [IO.Path]::GetFullPath((Join-Path $output 'LocalMultimodalLLM'))
    if ($resolvedStage -ne $expectedStage -or
        -not $resolvedStage.StartsWith($output.TrimEnd('\') + '\', [StringComparison]::OrdinalIgnoreCase) -or
        ((Get-Item -LiteralPath $resolvedStage).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw 'Refusing to remove a staging tree outside the newly created output.'
    }
    Remove-Item -LiteralPath $resolvedStage -Recurse -Force
    Write-Host 'Verified archive retained; temporary extracted stage removed (use -KeepStaging to retain it).'
}

Write-Host ("Created Fab Starter Core ZIP: {0} ({1:N2} GiB)" -f $zipPath, ($zipBytes / 1GB)) -ForegroundColor Green
Write-Host "SHA-256: $zipHash" -ForegroundColor Green
