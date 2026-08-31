param(
    [Parameter()]
    [string]$PluginPath,

    [Parameter(Mandatory = $true)]
    [string]$OutputPath,

    [Parameter()]
    [ValidateSet("Core", "Full", "Fab")]
    [string]$Profile = "Full"
)

$ErrorActionPreference = "Stop"
if ([string]::IsNullOrWhiteSpace($PluginPath)) {
    $PluginPath = Split-Path -Parent $PSScriptRoot
}

$source = (Resolve-Path -LiteralPath $PluginPath).Path
$destination = [IO.Path]::GetFullPath($OutputPath)
if (Test-Path -LiteralPath $destination) {
    throw "Release output already exists; choose a new empty path: $destination"
}

New-Item -ItemType Directory -Path $destination | Out-Null

foreach ($file in @(
    "LocalMultimodalLLM.uplugin", "README.md", "LICENSE", "NOTICE", "THIRD_PARTY_NOTICES.md",
    "AGENTS.md", "llms.txt"
)) {
    Copy-Item -LiteralPath (Join-Path $source $file) -Destination (Join-Path $destination $file)
}

foreach ($directory in @("Config", "Content", "Docs", "Examples", "Resources", "Scripts", "Source")) {
    Copy-Item -LiteralPath (Join-Path $source $directory) -Destination $destination -Recurse
}

# Automation tests are maintainer-only. Excluding them keeps the customer
# source package lean and prevents Unreal's generated Intermediate filenames
# from exceeding Windows path limits on deeply nested reviewer machines.
$testSources = Join-Path $destination "Source/LocalMultimodalLLM/Private/Tests"
if (Test-Path -LiteralPath $testSources -PathType Container) {
    Remove-Item -LiteralPath $testSources -Recurse -Force
}

if ($Profile -in @("Core", "Fab")) {
    $llamaRuntime = Join-Path $destination "Source/ThirdParty/LlamaCpp/Bin/Win64"
    foreach ($cudaFile in @("ggml-cuda.dll", "cudart64_12.dll", "cublas64_12.dll", "cublasLt64_12.dll")) {
        $candidate = Join-Path $llamaRuntime $cudaFile
        if (Test-Path -LiteralPath $candidate -PathType Leaf) {
            Remove-Item -LiteralPath $candidate -Force
        }
    }
}

# Fab requires the license selected on the listing to be authoritative and does
# not allow external EULA, licensing, conduct, or policy files inside the
# uploaded product. The public repository and non-Fab release profiles retain
# the full legal inventory; only this dedicated marketplace artifact omits it.
if ($Profile -eq "Fab") {
    foreach ($relative in @(
        "LICENSE",
        "NOTICE",
        "THIRD_PARTY_NOTICES.md",
        "Docs/Attribution.md",
        "Docs/Privacy.md",
        "Source/ThirdParty/LlamaCpp/LICENSE",
        "Source/ThirdParty/SherpaOnnx/LICENSE",
        "Source/ThirdParty/SherpaOnnx/ONNXRUNTIME-LICENSE"
    )) {
        $candidate = Join-Path $destination $relative
        if (Test-Path -LiteralPath $candidate) {
            Remove-Item -LiteralPath $candidate -Force
        }
    }

    # Fab prohibits executable/program-launching integrations. Preserve these
    # optional Python-sidecar providers in the public source repository, but do
    # not submit their implementations in the marketplace build. The runtime
    # module derives LOCAL_MULTIMODAL_LLM_WITH_EXTERNAL_PROCESS_TTS from the
    # presence of these source files, so the pruned source remains compilable
    # and continues to provide native Pocket TTS.
    foreach ($relative in @(
        "Source/LocalMultimodalLLM/Private/Speech/ChatterboxTurboTextToSpeechBackend.cpp",
        "Source/LocalMultimodalLLM/Private/Speech/ChatterboxTurboTextToSpeechBackend.h",
        "Source/LocalMultimodalLLM/Private/Speech/NeuTTS2ETextToSpeechBackend.cpp",
        "Source/LocalMultimodalLLM/Private/Speech/NeuTTS2ETextToSpeechBackend.h"
    )) {
        $candidate = Join-Path $destination $relative
        if (Test-Path -LiteralPath $candidate -PathType Leaf) {
            Remove-Item -LiteralPath $candidate -Force
        }
    }
}

& powershell.exe -NoProfile -ExecutionPolicy Bypass -File `
    (Join-Path $destination "Scripts/ValidateDistribution.ps1") `
    -PluginPath $destination -Profile $Profile
if ($LASTEXITCODE -ne 0) {
    throw "Prepared release candidate failed distribution validation"
}

# Maintainer PowerShell automation is used to assemble and validate the
# release, not by the installed runtime. Never place it in the Fab payload.
if ($Profile -eq "Fab") {
    $stagedScripts = Join-Path $destination "Scripts"
    if (Test-Path -LiteralPath $stagedScripts -PathType Container) {
        Remove-Item -LiteralPath $stagedScripts -Recurse -Force
    }
}

$bytes = (Get-ChildItem -LiteralPath $destination -File -Recurse | Measure-Object Length -Sum).Sum
Write-Host ("Prepared clean {0} release candidate at {1} ({2:N1} MB)" -f `
    $Profile, $destination, ($bytes / 1MB)) -ForegroundColor Green
