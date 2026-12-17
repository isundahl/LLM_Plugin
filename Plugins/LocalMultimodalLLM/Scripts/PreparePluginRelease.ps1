param(
    [Parameter()]
    [string]$PluginPath,

    [Parameter(Mandatory = $true)]
    [string]$OutputPath,

    [Parameter()]
    [ValidateSet("Core", "Full", "Fab")]
    [string]$Profile = "Full",

    [ValidateSet("5.8", "5.9")]
    [string]$EngineVersion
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
. (Join-Path $PSScriptRoot 'MaintainerStorage.ps1')
$workspace = [IO.Path]::GetFullPath((Join-Path $source '../..'))
$cudaNames = @('ggml-cuda.dll', 'cudart64_12.dll', 'cublas64_12.dll', 'cublasLt64_12.dll')
# Enumerate the lean payload first. In particular, do not copy the ~1 GiB CUDA
# set into a Core/Fab stage only to delete it afterward.
$payload = @(foreach ($directory in @('Config', 'Content', 'Docs', 'Examples', 'Resources', 'Scripts', 'Source')) {
    Get-ChildItem -LiteralPath (Join-Path $source $directory) -File -Recurse | Where-Object {
        $relative = $_.FullName.Substring($source.Length + 1).Replace('\', '/')
        $relative -notlike 'Source/LocalMultimodalLLM/Private/Tests/*' -and
        -not ($Profile -eq 'Fab' -and ($relative -like 'Source/ThirdParty/PocketTts/DependencyLicenses/*' -or
            $relative -eq 'Source/ThirdParty/PocketTts/UPSTREAM_LICENSE' -or
            $relative -eq 'Source/ThirdParty/PocketTts/DEPENDENCY_NOTICES.md')) -and
        -not ($Profile -in @('Core', 'Fab') -and
            $relative -like 'Source/ThirdParty/LlamaCpp/Bin/Win64/*' -and $_.Name -in $cudaNames)
    }
})
$payloadBytes = ($payload | Measure-Object Length -Sum).Sum
Assert-MaintainerStorageBudget -Workspace $workspace -OutputPath $destination -RequiredAdditionalBytes ([int64]$payloadBytes + 1MB)

New-Item -ItemType Directory -Path $destination | Out-Null

foreach ($file in @(
    "LocalMultimodalLLM.uplugin", "README.md", "LICENSE", "NOTICE", "THIRD_PARTY_NOTICES.md",
    "AGENTS.md", "llms.txt"
)) {
    Copy-Item -LiteralPath (Join-Path $source $file) -Destination (Join-Path $destination $file)
}

# Only retarget the staged copy, never the source checkout.
$descriptorPath = Join-Path $destination "LocalMultimodalLLM.uplugin"
$descriptor = Get-Content -LiteralPath $descriptorPath -Raw -Encoding UTF8 | ConvertFrom-Json
if (-not $EngineVersion) { $EngineVersion = ([version]$descriptor.EngineVersion).ToString(2) }
if ($descriptor.EngineVersion -ne "$EngineVersion.0") {
    $descriptor.EngineVersion = "$EngineVersion.0"
    [IO.File]::WriteAllText($descriptorPath, ($descriptor | ConvertTo-Json -Depth 32), [Text.UTF8Encoding]::new($false))
}

foreach ($file in $payload) {
    $target = Join-Path $destination $file.FullName.Substring($source.Length + 1)
    New-Item -ItemType Directory -Path (Split-Path -Parent $target) -Force | Out-Null
    Copy-Item -LiteralPath $file.FullName -Destination $target
}

$recipePath = Join-Path $destination "Examples/AIIntegration/integration.recipe.json"
$recipe = Get-Content -LiteralPath $recipePath -Raw -Encoding UTF8 | ConvertFrom-Json
if ($recipe.compatibility.unrealEngine -ne $EngineVersion) {
    $recipe.compatibility.unrealEngine = $EngineVersion
    [IO.File]::WriteAllText($recipePath, ($recipe | ConvertTo-Json -Depth 32), [Text.UTF8Encoding]::new($false))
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
        "Source/LocalMultimodalLLM/Private/Speech/NeuTTS2ETextToSpeechBackend.h",
        "Source/LocalMultimodalLLM/Private/Speech/KittenNanoTextToSpeechBackend.cpp",
        "Source/LocalMultimodalLLM/Private/Speech/KittenNanoTextToSpeechBackend.h"
    )) {
        $candidate = Join-Path $destination $relative
        if (Test-Path -LiteralPath $candidate -PathType Leaf) {
            Remove-Item -LiteralPath $candidate -Force
        }
    }
}

& powershell.exe -NoProfile -ExecutionPolicy Bypass -File `
    (Join-Path $destination "Scripts/ValidateDistribution.ps1") `
    -PluginPath $destination -Profile $Profile -EngineVersion $EngineVersion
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
