param(
    [Parameter()]
    [string]$PluginPath,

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
$plugin = (Resolve-Path -LiteralPath $PluginPath).Path
$errors = [System.Collections.Generic.List[string]]::new()

function Require-File([string]$RelativePath) {
    if (-not (Test-Path -LiteralPath (Join-Path $plugin $RelativePath) -PathType Leaf)) {
        $errors.Add("Missing required file: $RelativePath")
    }
}

foreach ($path in @(
    "LocalMultimodalLLM.uplugin",
    "README.md",
    "AGENTS.md",
    "llms.txt",
    "Config/FilterPlugin.ini",
    "Resources/Icon128.png",
    "Source/ThirdParty/PocketTts/Bin/Win64/local_pocket_tts.dll",
    "Source/ThirdParty/PocketTts/Include/local_pocket.h",
    "Source/ThirdParty/PocketTts/VERSION.json",
    "Source/ThirdParty/LlamaCpp/Lib/Win64/llama.lib",
    "Source/ThirdParty/LlamaCpp/Lib/Win64/mtmd.lib",
    "Source/ThirdParty/LlamaCpp/Lib/Win64/ggml.lib",
    "Source/ThirdParty/LlamaCpp/Lib/Win64/ggml-base.lib",
    "Content/LocalMultimodalLLM/Voices/README.md",
    "Content/LocalMultimodalLLM/Voices/pocket-caro-davy.wav",
    "Content/LocalMultimodalLLM/Voices/pocket-bill-boerst.wav",
    "Content/LocalMultimodalLLM/Voices/pocket-peter-yearsley.wav",
    "Content/LocalMultimodalLLM/Voices/pocket-stuart-bell.wav"
)) {
    Require-File $path
}

if ($Profile -ne "Fab") {
    foreach ($path in @(
        "LICENSE", "NOTICE", "THIRD_PARTY_NOTICES.md",
        "Source/ThirdParty/PocketTts/UPSTREAM_LICENSE",
        "Source/ThirdParty/PocketTts/DEPENDENCY_NOTICES.md",
        "Source/ThirdParty/SherpaOnnx/ONNXRUNTIME-LICENSE",
        "Source/ThirdParty/LlamaCpp/LICENSE",
        "Source/ThirdParty/SherpaOnnx/LICENSE"
    )) { Require-File $path }
}

$noticePath = Join-Path $plugin "NOTICE"
if (Test-Path -LiteralPath $noticePath -PathType Leaf) {
    $noticeText = Get-Content -LiteralPath $noticePath -Raw
    if ($noticeText -notmatch [regex]::Escape("Ian Sundahl")) {
        $errors.Add("NOTICE does not preserve the Ian Sundahl attribution")
    }
    if ($noticeText -notmatch [regex]::Escape("VolleyWorks Studios")) {
        $errors.Add("NOTICE does not preserve the VolleyWorks Studios attribution")
    }
}

$descriptorPath = Join-Path $plugin "LocalMultimodalLLM.uplugin"
if (Test-Path -LiteralPath $descriptorPath -PathType Leaf) {
    $descriptorText = Get-Content -LiteralPath $descriptorPath -Raw
    if ($descriptorText -notmatch [regex]::Escape("Ian Sundahl") -or
        $descriptorText -notmatch [regex]::Escape("VolleyWorks Studios")) {
        $errors.Add("Plug-in metadata does not identify Ian Sundahl and VolleyWorks Studios")
    }
    try {
        $descriptor = $descriptorText | ConvertFrom-Json
        if ($descriptor.EngineVersion -notin @("5.8.0", "5.9.0")) {
            $errors.Add("EngineVersion must be 5.8.0 or 5.9.0 (not the installed patch version)")
        } elseif ($EngineVersion -and $descriptor.EngineVersion -ne "$EngineVersion.0") {
            $errors.Add("Expected UE $EngineVersion but the descriptor targets $($descriptor.EngineVersion)")
        }
        foreach ($module in @($descriptor.Modules)) {
            if (-not $module.PlatformAllowList -or "Win64" -notin @($module.PlatformAllowList)) {
                $errors.Add("Module '$($module.Name)' must include Win64 in PlatformAllowList")
            }
        }
        if (-not (@($descriptor.Plugins) | Where-Object { $_.Name -eq "AudioCapture" -and $_.Enabled })) {
            $errors.Add("The required built-in AudioCapture dependency is not enabled in the descriptor")
        }
        if ($descriptor.Description -notmatch "Audio Capture") {
            $errors.Add("The descriptor description must disclose the Audio Capture dependency")
        }
    }
    catch {
        $errors.Add("Invalid plug-in descriptor JSON: $($_.Exception.Message)")
    }
}

$llamaRuntime = "Source/ThirdParty/LlamaCpp/Bin/Win64"
foreach ($dll in @(
    "llama.dll", "mtmd.dll", "ggml.dll", "ggml-base.dll",
    "ggml-cpu-x64.dll", "ggml-cpu-sse42.dll",
    "ggml-cpu-sandybridge.dll", "ggml-cpu-haswell.dll",
    "ggml-cpu-skylakex.dll", "ggml-cpu-cannonlake.dll",
    "ggml-cpu-cascadelake.dll", "ggml-cpu-icelake.dll",
    "ggml-cpu-alderlake.dll", "ggml-vulkan.dll"
)) {
    Require-File "$llamaRuntime/$dll"
}

if ($Profile -eq "Full") {
    foreach ($dll in @("ggml-cuda.dll", "cudart64_12.dll", "cublas64_12.dll", "cublasLt64_12.dll")) {
        Require-File "$llamaRuntime/$dll"
    }
}

foreach ($dll in @("sherpa-onnx-c-api.dll", "onnxruntime.dll", "onnxruntime_providers_shared.dll")) {
    Require-File "Source/ThirdParty/SherpaOnnx/Bin/Win64/$dll"
}
Require-File "Source/ThirdParty/SherpaOnnx/Lib/Win64/sherpa-onnx-c-api.lib"

$forbiddenDirectories = Get-ChildItem -LiteralPath $plugin -Directory -Recurse -Force |
    Where-Object { $_.Name -in @("Binaries", "Build", "Intermediate", "Saved", "__pycache__", ".venv", "venv") }
foreach ($directory in $forbiddenDirectories) {
    $errors.Add("Generated/development directory present: $($directory.FullName.Substring($plugin.Length + 1))")
}

$forbiddenFiles = Get-ChildItem -LiteralPath $plugin -File -Recurse -Force |
    Where-Object {
        $_.Extension -in @(".pdb", ".obj", ".pyc", ".gguf", ".onnx", ".pt", ".pth", ".safetensors") -or
        ($_.Extension -eq ".wav" -and $_.FullName -notlike "*Content*")
    }
foreach ($file in $forbiddenFiles) {
    $errors.Add("Generated/model/test artifact present: $($file.FullName.Substring($plugin.Length + 1))")
}

foreach ($requiredDoc in @(
    "Docs/UserGuide.md",
    "Docs/AIQuickStart.md",
    "Docs/Packaging.md",
    "Docs/StarterModels.md",
    "Docs/VisionDevelopment.md",
    "Docs/TextToSpeech.md",
    "Docs/SpeechToText.md"
)) {
    Require-File $requiredDoc
}
if ($Profile -ne "Fab") { Require-File "Docs/Privacy.md" }
Require-File "Examples/AIIntegration/integration.recipe.json"
$recipePath = Join-Path $plugin "Examples/AIIntegration/integration.recipe.json"
if ($descriptor -and (Test-Path -LiteralPath $recipePath -PathType Leaf)) {
    $recipe = Get-Content -LiteralPath $recipePath -Raw -Encoding UTF8 | ConvertFrom-Json
    if ("$($recipe.compatibility.unrealEngine).0" -ne $descriptor.EngineVersion) {
        $errors.Add("Integration recipe and plug-in descriptor target different engine versions")
    }
}

$restrictedVoiceFiles = Get-ChildItem -LiteralPath $plugin -File -Recurse -Force |
    Where-Object {
        $_.Extension -eq ".wav" -and
        ($_.FullName -match "[\\/](EARS|Expresso|test_wavs)[\\/]")
    }
foreach ($file in $restrictedVoiceFiles) {
    $errors.Add("Restricted or unapproved reference voice present: $($file.FullName.Substring($plugin.Length + 1))")
}

$codeFiles = Get-ChildItem -LiteralPath (Join-Path $plugin "Source") -File -Recurse -Force |
    Where-Object { $_.Name -match '\.(h|hpp|c|cc|cpp|cs)$' }
foreach ($file in $codeFiles) {
    $firstLine = Get-Content -LiteralPath $file.FullName -TotalCount 1
    if ($firstLine -notmatch "VolleyWorks Studios" -or $firstLine -notmatch "2026") {
        $errors.Add("Source file is missing the publisher/year notice on its first line: $($file.FullName.Substring($plugin.Length + 1))")
    }
}

foreach ($file in Get-ChildItem -LiteralPath $plugin -File -Recurse -Force) {
    $relative = "LocalMultimodalLLM/" + $file.FullName.Substring($plugin.Length + 1).Replace("\", "/")
    if ($relative.Length -gt 170) {
        $errors.Add("Fab path exceeds 170 characters ($($relative.Length)): $relative")
    }
}

if ($Profile -in @("Core", "Fab")) {
    foreach ($dll in @("ggml-cuda.dll", "cudart64_12.dll", "cublas64_12.dll", "cublasLt64_12.dll")) {
        if (Test-Path -LiteralPath (Join-Path $plugin "$llamaRuntime/$dll")) {
            $errors.Add("CUDA file is present in Core profile: $dll")
        }
    }
}

$contentRoot = Join-Path $plugin "Content"
if (Test-Path -LiteralPath $contentRoot -PathType Container) {
    $contentChildren = @(Get-ChildItem -LiteralPath $contentRoot -Force)
    foreach ($child in $contentChildren) {
        if (-not $child.PSIsContainer -or $child.Name -ne "LocalMultimodalLLM") {
            $errors.Add("Content must contain only the LocalMultimodalLLM pack folder; found: $($child.Name)")
        }
    }
}

if ($Profile -eq "Fab") {
    $forbiddenLegalFiles = Get-ChildItem -LiteralPath $plugin -File -Recurse -Force | Where-Object {
        $_.Name -match '(?i)(^|[-_])(license|licence|eula|notice|privacy|policy|conduct)([-_.]|$)' -or
        $_.Name -match '(?i)^copying([-.].*)?$' -or
        $_.Name -match '(?i)^third.party.notices'
    }
    foreach ($file in $forbiddenLegalFiles) {
        $errors.Add("External license/policy file is not allowed in the Fab profile: $($file.FullName.Substring($plugin.Length + 1))")
    }
    if (Test-Path -LiteralPath (Join-Path $plugin "ModelLicenses")) {
        $errors.Add("ModelLicenses is not allowed in the Fab profile; declarations are submitted separately to Fab")
    }
}

if ($errors.Count -gt 0) {
    Write-Host "Distribution validation failed ($($errors.Count) issue(s)):" -ForegroundColor Red
    $errors | ForEach-Object { Write-Host " - $_" }
    exit 1
}

$bytes = (Get-ChildItem -LiteralPath $plugin -File -Recurse | Measure-Object Length -Sum).Sum
Write-Host ("Distribution validation passed: {0} profile, {1:N1} MB" -f $Profile, ($bytes / 1MB)) -ForegroundColor Green
