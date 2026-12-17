param(
    [Parameter(Mandatory = $true)]
    [string]$PluginPath,

    [ValidateSet("5.8", "5.9")]
    [string]$EngineVersion
)

$ErrorActionPreference = "Stop"
$root = (Resolve-Path -LiteralPath $PluginPath).Path
$errors = [System.Collections.Generic.List[string]]::new()

function Require-File([string]$RelativePath) {
    if (-not (Test-Path -LiteralPath (Join-Path $root $RelativePath) -PathType Leaf)) {
        $errors.Add("Missing required Fab Starter file: $RelativePath")
    }
}

if ((Split-Path -Leaf $root) -ne "LocalMultimodalLLM") {
    $errors.Add("Fab archive root must be named LocalMultimodalLLM")
}

foreach ($path in @(
    "LocalMultimodalLLM.uplugin", "README.md", "AGENTS.md", "llms.txt",
    "Docs/AIQuickStart.md", "Docs/UserGuide.md",
    "Examples/AIIntegration/integration.recipe.json",
    "Content/LocalMultimodalLLM/Examples/DA_ExampleLocalLLMToolSet.uasset",
    "Content/LocalMultimodalLLM/Voices/pocket-caro-davy.wav",
    "Content/LocalMultimodalLLM/Voices/pocket-bill-boerst.wav",
    "Content/LocalMultimodalLLM/Voices/pocket-peter-yearsley.wav",
    "Content/LocalMultimodalLLM/Voices/pocket-stuart-bell.wav",
    "Source/LocalMultimodalLLM/LocalMultimodalLLM.Build.cs",
    "Source/ThirdParty/LlamaCpp/Lib/Win64/llama.lib",
    "Source/ThirdParty/SherpaOnnx/Lib/Win64/sherpa-onnx-c-api.lib",
    "Source/ThirdParty/LlamaCpp/Bin/Win64/llama.dll",
    "Source/ThirdParty/LlamaCpp/Bin/Win64/ggml-vulkan.dll",
    "Source/ThirdParty/SherpaOnnx/Bin/Win64/sherpa-onnx-c-api.dll",
    "Models/Gemma4E2B/gemma-4-e2b-it-qat.localllm.json",
    "Models/Gemma4E2B/gemma-4-E2B-it-qat-UD-Q4_K_XL.gguf",
    "Models/sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8/encoder.int8.onnx",
    "Models/sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8/decoder.int8.onnx",
    "Models/sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8/joiner.int8.onnx",
    "Models/sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8/tokens.txt",
    "Models/sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8/bpe.vocab",
    "Models/PocketTTS/english_18m_refl_2026-10/model.safetensors",
    "Models/PocketTTS/english_18m_refl_2026-10/tokenizer.model",
    "SHA256SUMS.txt"
)) { Require-File $path }

$descriptor = Get-Content -LiteralPath (Join-Path $root "LocalMultimodalLLM.uplugin") -Raw -Encoding UTF8 | ConvertFrom-Json
$recipe = Get-Content -LiteralPath (Join-Path $root "Examples/AIIntegration/integration.recipe.json") -Raw -Encoding UTF8 | ConvertFrom-Json
if ($descriptor.EngineVersion -notin @("5.8.0", "5.9.0") -or
    ($EngineVersion -and $descriptor.EngineVersion -ne "$EngineVersion.0") -or
    "$($recipe.compatibility.unrealEngine).0" -ne $descriptor.EngineVersion) {
    $errors.Add("Fab target, plug-in descriptor and integration recipe must agree on UE 5.8 or 5.9")
}

$contentRoot = Join-Path $root "Content"
if (-not (Test-Path -LiteralPath $contentRoot -PathType Container)) {
    $errors.Add("Fab plug-in must contain a Content directory")
}
else {
    foreach ($child in @(Get-ChildItem -LiteralPath $contentRoot -Force)) {
        if (-not $child.PSIsContainer -or $child.Name -ne "LocalMultimodalLLM") {
            $errors.Add("Content must contain only the LocalMultimodalLLM pack folder; found: $($child.Name)")
        }
    }
}

$forbiddenLegalFiles = Get-ChildItem -LiteralPath $root -File -Recurse -Force | Where-Object {
    $_.Name -match '(?i)(^|[-_])(license|licence|eula|notice|privacy|policy|conduct)([-_.]|$)' -or
    $_.Name -match '(?i)^copying([-.].*)?$' -or
    $_.Name -match '(?i)^third.party.notices'
}
foreach ($file in $forbiddenLegalFiles) {
    $errors.Add("External license/policy file is not allowed in the Fab archive: $($file.FullName.Substring($root.Length + 1))")
}
if (Test-Path -LiteralPath (Join-Path $root "ModelLicenses")) {
    $errors.Add("ModelLicenses must not be included in the Fab archive")
}

foreach ($cuda in @("ggml-cuda.dll", "cudart64_12.dll", "cublas64_12.dll", "cublasLt64_12.dll")) {
    if (Test-Path -LiteralPath (Join-Path $root "Source/ThirdParty/LlamaCpp/Bin/Win64/$cuda")) {
        $errors.Add("CUDA accelerator belongs in the separate NVIDIA package: $cuda")
    }
}

foreach ($deferred in @(
    "Models/Gemma4E2B/gemma-4-E2B-mmproj-F16.gguf",
    "Models/Gemma4E2B/mtp-gemma-4-E2B-it.gguf"
)) {
    if (Test-Path -LiteralPath (Join-Path $root $deferred)) {
        $errors.Add("Deferred v2/experimental asset is present: $deferred")
    }
}

$badDirectories = Get-ChildItem -LiteralPath $root -Directory -Recurse -Force |
    Where-Object { $_.Name -in @("Binaries", "Build", "Intermediate", "Saved", "__pycache__", ".venv", "venv", "test_wavs", "EARS", "Expresso") }
foreach ($directory in $badDirectories) {
    $errors.Add("Generated, test, or restricted directory is present: $($directory.FullName.Substring($root.Length + 1))")
}

$badFiles = Get-ChildItem -LiteralPath $root -File -Recurse -Force | Where-Object {
    $_.Extension -in @(".pdb", ".obj", ".pyc", ".pt", ".pth", ".ps1", ".bat", ".cmd", ".py", ".exe") -or
    (($_.Extension -in @(".gguf", ".onnx", ".safetensors")) -and
        -not $_.FullName.StartsWith((Join-Path $root "Models") + [IO.Path]::DirectorySeparatorChar,
            [StringComparison]::OrdinalIgnoreCase))
}
foreach ($file in $badFiles) {
    $errors.Add("Executable, script, generated, or misplaced model artifact is present: $($file.FullName.Substring($root.Length + 1))")
}


foreach ($sourceFile in Get-ChildItem -LiteralPath (Join-Path $root "Source") -File -Recurse -Force |
    Where-Object { $_.Extension -in @(".h", ".hpp", ".c", ".cc", ".cpp", ".cs") }) {
    $sourceText = Get-Content -LiteralPath $sourceFile.FullName -Raw
    if ($sourceText -match '(?i)python\.exe') {
        $errors.Add("Fab source must not launch an external Python executable: $($sourceFile.FullName.Substring($root.Length + 1))")
    }
}

foreach ($file in Get-ChildItem -LiteralPath $root -File -Recurse -Force) {
    $relative = "LocalMultimodalLLM/" + $file.FullName.Substring($root.Length + 1).Replace("\", "/")
    if ($relative.Length -gt 170) {
        $errors.Add("Fab path exceeds 170 characters ($($relative.Length)): $relative")
    }
}

$checksum = Join-Path $root "SHA256SUMS.txt"
if (Test-Path -LiteralPath $checksum -PathType Leaf) {
    $manifestPaths = [System.Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    foreach ($line in Get-Content -LiteralPath $checksum) {
        if ($line -notmatch '^([0-9a-fA-F]{64})  (.+)$') {
            $errors.Add("Malformed SHA256SUMS line: $line")
            continue
        }
        $expected = $Matches[1].ToLowerInvariant()
        $relative = $Matches[2]
        [void]$manifestPaths.Add($relative)
        $filePath = Join-Path $root $relative.Replace("/", [IO.Path]::DirectorySeparatorChar)
        if (-not (Test-Path -LiteralPath $filePath -PathType Leaf)) {
            $errors.Add("SHA256SUMS references a missing file: $relative")
            continue
        }
        $actual = (Get-FileHash -LiteralPath $filePath -Algorithm SHA256).Hash.ToLowerInvariant()
        if ($actual -ne $expected) { $errors.Add("Checksum mismatch: $relative") }
    }
    $assets = @(
        Get-ChildItem -LiteralPath (Join-Path $root "Models") -File -Recurse
        Get-ChildItem -LiteralPath (Join-Path $root "Content/LocalMultimodalLLM/Voices") -File |
            Where-Object { $_.Extension -eq ".wav" }
    )
    foreach ($asset in $assets) {
        $relative = $asset.FullName.Substring($root.Length + 1).Replace("\", "/")
        if (-not $manifestPaths.Contains($relative)) {
            $errors.Add("Model or voice asset is absent from SHA256SUMS: $relative")
        }
    }
}

if ($errors.Count -gt 0) {
    Write-Host "Fab Starter Core validation failed ($($errors.Count) issue(s)):" -ForegroundColor Red
    $errors | ForEach-Object { Write-Host " - $_" }
    exit 1
}

$bytes = (Get-ChildItem -LiteralPath $root -File -Recurse | Measure-Object Length -Sum).Sum
Write-Host ("Fab Starter Core validation passed: {0:N2} GiB" -f ($bytes / 1GB)) -ForegroundColor Green

