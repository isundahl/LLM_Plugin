param(
    [string]$SourceDirectory,
    [ValidatePattern('^[0-9a-fA-F]{40}$')][string]$Revision = '171527522610996f5f0acf12334e185156ca8f44',
    [ValidatePattern('^[0-9a-fA-F]{12}$')][string]$ReuseWorkspaceFrom,
    [ValidatePattern('^(v[0-9]+\.[0-9]+\.[0-9]+|b[0-9]+)$')][string]$UpstreamTag,
    [ValidateRange(1,32)][int]$Jobs = 8,
    [switch]$Install
)
$ErrorActionPreference = 'Stop'
$Workspace = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../..'))
$NativeRoot = Join-Path $Workspace 'Saved/NativeArtifacts/LlamaCpp'
$RevisionLabel = $Revision.Substring(0, 12)
if ($ReuseWorkspaceFrom -and $Install) { throw 'Build and validate the reused workspace before installing its new ABI set.' }
if ($ReuseWorkspaceFrom -and -not $UpstreamTag) { throw 'A release tag and matching full commit are required to retarget a workspace.' }
$WorkspaceLabel = if ($ReuseWorkspaceFrom) { $ReuseWorkspaceFrom } else { $RevisionLabel }
$RunRoot = Join-Path $NativeRoot $WorkspaceLabel
$Source = Join-Path $RunRoot 'source'
$Build = Join-Path $RunRoot 'b'
# Keep the last known-good staged files until the candidate passes smoke.
$Stage = Join-Path $RunRoot $(if ($ReuseWorkspaceFrom) { "stage-runtime-$RevisionLabel" } else { 'stage-runtime' })
. (Join-Path $PSScriptRoot 'MaintainerStorage.ps1')
Assert-MaintainerStorageBudget -Workspace $Workspace -OutputPath $RunRoot -RequiredAdditionalBytes 8GB
# Reuse this revision's incremental build; do not silently multiply full native
# trees on every upgrade. Moving an old workspace requires an explicit review.
$OtherWorkspaces = @(Get-ChildItem -LiteralPath $NativeRoot -Directory -ErrorAction SilentlyContinue |
    Where-Object { $_.Name -match '^[0-9a-fA-F]{12,40}$' -and $_.FullName -ne $RunRoot })
if ($OtherWorkspaces.Count) { throw "Review the previous native workspace before creating another: $($OtherWorkspaces.FullName -join ', ')" }
if ($ReuseWorkspaceFrom -and -not (Test-Path -LiteralPath (Join-Path $Source '.git') -PathType Container)) {
    throw "Reuse requires the existing owned Git checkout: $Source"
}
$VsRoot = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools'
$VcVars = "$VsRoot\VC\Auxiliary\Build\vcvars64.bat"
$Ninja = "$VsRoot\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe"
$CudaRoot = 'C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v12.8'
$VulkanRoot = 'C:\VulkanSDK\1.4.350.0'
foreach ($Required in @($VcVars, $Ninja, "$CudaRoot/bin/nvcc.exe", "$VulkanRoot/Bin/glslc.exe")) {
    if (-not (Test-Path -LiteralPath $Required)) { throw "Missing build prerequisite: $Required" }
}
New-Item -ItemType Directory -Path $RunRoot -Force | Out-Null
if (-not (Test-Path -LiteralPath $Source)) {
    $Origin = if ($SourceDirectory) { (Resolve-Path -LiteralPath $SourceDirectory).Path } else { 'https://github.com/ggml-org/llama.cpp.git' }
    # The supplied source is read-only. Checkout and build only in our own clone.
    & git clone --no-hardlinks --no-checkout $Origin $Source
    if ($LASTEXITCODE -ne 0) { throw 'Source clone failed' }
}
if ($ReuseWorkspaceFrom) {
    $Head = (& git -C $Source rev-parse --verify HEAD).Trim()
    if ($LASTEXITCODE -ne 0 -or (-not $Head.StartsWith($ReuseWorkspaceFrom, [StringComparison]::OrdinalIgnoreCase) -and
        $Head -ne $Revision)) { throw "Unexpected revision in the owned workspace: $Head" }
    $Changes = & git -C $Source --no-optional-locks status --porcelain
    if ($LASTEXITCODE -ne 0 -or $Changes) { throw 'Owned source must be clean before switching revisions.' }
}
if ($UpstreamTag) {
    Write-Host "Importing upstream llama.cpp $UpstreamTag into $Source"
    # Do not update the source checkout this clone may originally have come from.
    & git -C $Source -c fetch.recurseSubmodules=false fetch --no-tags https://github.com/ggml-org/llama.cpp.git "refs/tags/$UpstreamTag"
    if ($LASTEXITCODE -ne 0) { throw "Upstream release import failed: $UpstreamTag" }
    $Fetched = (& git -C $Source rev-parse --verify 'FETCH_HEAD^{commit}').Trim()
    if ($LASTEXITCODE -ne 0 -or $Fetched -ne $Revision) { throw "Release tag resolved to $Fetched instead of $Revision" }
}
& git -C $Source checkout --detach $Revision
if ($LASTEXITCODE -ne 0) { throw 'Pinned revision unavailable in source clone' }
$Commit = (& git -C $Source rev-parse HEAD).Trim()
if (& git -C $Source status --porcelain) { throw 'Owned source is dirty; use a new revision directory.' }
$Drive = @('R', 'T', 'U', 'V', 'X', 'Y', 'Z') | Where-Object { -not (Test-Path "${_}:\") } | Select-Object -First 1
if (Test-Path -LiteralPath (Join-Path $Build 'CMakeCache.txt')) {
    $CachedPath = Select-String -LiteralPath (Join-Path $Build 'CMakeCache.txt') -Pattern '^CMAKE_HOME_DIRECTORY:INTERNAL=([A-Za-z]):[/\\]source$'
    if ($CachedPath) {
        $Drive = $CachedPath.Matches[0].Groups[1].Value.ToUpperInvariant()
        if (Test-Path "${Drive}:\") { throw "The cached incremental build needs drive ${Drive}:; it is currently in use." }
    }
}
if (-not $Drive) { throw 'No free drive letter for a short native build path.' }
& subst "${Drive}:" $RunRoot
if ($LASTEXITCODE -ne 0) { throw 'Could not create short build path.' }
try {
$Source = "${Drive}:\source"
$Build = "${Drive}:\b"
$Environment = & cmd.exe /d /s /c "`"$VcVars`" -vcvars_ver=14.39 >nul && set"
if ($LASTEXITCODE -ne 0) { throw 'MSVC environment initialization failed' }
foreach ($Line in $Environment) {
    if ($Line -match '^([^=]+)=(.*)$') { Set-Item -Path "Env:$($matches[1])" -Value $matches[2] }
}
$env:VULKAN_SDK = $VulkanRoot
$env:PATH = "$CudaRoot\bin;$VulkanRoot\Bin;$env:PATH"
$Architectures = '50-virtual;61-virtual;70-virtual;75-virtual;80-virtual;86-real;89-real;90-virtual;120a-real'
$Arguments = @('-S', $Source, '-B', $Build, '-G', 'Ninja',
    "-DCMAKE_MAKE_PROGRAM=$Ninja", '-DCMAKE_BUILD_TYPE=Release', '-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL',
    "-DCMAKE_CUDA_COMPILER=$CudaRoot\bin\nvcc.exe", "-DCMAKE_CUDA_ARCHITECTURES=$Architectures",
    '-DCMAKE_CUDA_FLAGS=-allow-unsupported-compiler', '-DBUILD_SHARED_LIBS=ON', '-DGGML_BACKEND_DL=ON',
    '-DGGML_NATIVE=OFF', '-DGGML_CPU=ON', '-DGGML_CPU_ALL_VARIANTS=ON', '-DGGML_CUDA=ON',
    '-DGGML_CUDA_NCCL=OFF', '-DGGML_VULKAN=ON', '-DGGML_OPENMP=OFF', '-DGGML_CCACHE=OFF',
    '-DLLAMA_BUILD_TOOLS=ON', '-DLLAMA_BUILD_APP=OFF', '-DLLAMA_BUILD_SERVER=OFF',
    '-DLLAMA_BUILD_TESTS=OFF', '-DLLAMA_BUILD_EXAMPLES=OFF', '-DLLAMA_CURL=OFF')
& cmake @Arguments
if ($LASTEXITCODE -ne 0) { throw 'llama.cpp configuration failed' }
& cmake --build $Build --parallel $Jobs
if ($LASTEXITCODE -ne 0) { throw 'llama.cpp build failed' }
foreach ($Directory in @('Include', 'Lib/Win64', 'Bin/Win64')) {
    New-Item -ItemType Directory -Path (Join-Path $Stage $Directory) -Force | Out-Null
}
Get-ChildItem -LiteralPath "$Source/ggml/include" -Filter '*.h' | Copy-Item -Destination "$Stage/Include"
Get-ChildItem -LiteralPath "$Source/include" -Filter '*.h' | Copy-Item -Destination "$Stage/Include"
Copy-Item -LiteralPath "$Source/tools/mtmd/mtmd.h", "$Source/tools/mtmd/mtmd-helper.h" -Destination "$Stage/Include"
foreach ($Header in Get-ChildItem -LiteralPath "$Stage/Include" -Filter '*.h') {
    $Notice = "// Copyright notices remain governed by the upstream license; distributed by VolleyWorks Studios, 2026.`n"
    [IO.File]::WriteAllText($Header.FullName, $Notice + [IO.File]::ReadAllText($Header.FullName), [Text.UTF8Encoding]::new($false))
}
Get-ChildItem -LiteralPath "$Build/bin" -Filter '*.dll' |
    Where-Object Name -match '^(llama|mtmd|ggml|ggml-base|ggml-cuda|ggml-vulkan|ggml-cpu-.+)\.dll$' |
    Copy-Item -Destination "$Stage/Bin/Win64"
foreach ($Library in @('llama', 'mtmd', 'ggml', 'ggml-base')) {
    $Matches = @(Get-ChildItem -LiteralPath $Build -Recurse -File -Filter "$Library.lib")
    if ($Matches.Count -ne 1) { throw "Expected one import library for $Library, found $($Matches.Count)" }
    Copy-Item -LiteralPath $Matches[0].FullName -Destination "$Stage/Lib/Win64"
}
foreach ($Runtime in @('cudart64_12.dll', 'cublas64_12.dll', 'cublasLt64_12.dll')) {
    Copy-Item -LiteralPath "$CudaRoot/bin/$Runtime" -Destination "$Stage/Bin/Win64"
}
foreach ($Dll in @('llama.dll', 'mtmd.dll', 'ggml.dll', 'ggml-base.dll', 'ggml-cuda.dll', 'ggml-vulkan.dll')) {
    if (-not (Test-Path -LiteralPath "$Stage/Bin/Win64/$Dll")) { throw "Incomplete staged runtime: $Dll" }
}
if (-not (Get-ChildItem -LiteralPath "$Stage/Bin/Win64" -Filter 'ggml-cpu-*.dll')) { throw 'Missing CPU variants' }
Copy-Item -LiteralPath "$Source/LICENSE" -Destination $Stage
$GgmlCmake = Get-Content -LiteralPath "$Source/ggml/CMakeLists.txt" -Raw
$GgmlVersion = (@('MAJOR', 'MINOR', 'PATCH') | ForEach-Object {
    if ($GgmlCmake -notmatch "set\(GGML_VERSION_$_ ([0-9]+)\)") { throw 'Could not read ggml version' }
    $matches[1]
}) -join '.'
@("llama.cpp commit: $Commit", "ggml version: $GgmlVersion", "CUDA toolkit: $CudaRoot", "CUDA architectures: $Architectures", "Vulkan SDK: $VulkanRoot",
    'MSVC toolset: 14.39; dynamic CRT (/MD)', 'Build configuration: Release, Win64, shared libraries, dynamic backends',
    "CMake options: $($Arguments -join ' ')") | Set-Content -LiteralPath "$Stage/Version.txt" -Encoding UTF8
Get-ChildItem -LiteralPath $Stage -Recurse -File | Where-Object Name -ne 'ArtifactHashes.sha256' |
    ForEach-Object { "$((Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLower())  $($_.FullName.Substring($Stage.Length + 1))" } |
    Set-Content -LiteralPath "$Stage/ArtifactHashes.sha256" -Encoding UTF8
if ($Install) {
    if (Get-Process UnrealEditor, UnrealEditor-Cmd -ErrorAction SilentlyContinue) { throw 'Close Unreal before installing artifacts.' }
    $Destination = Join-Path $Workspace 'Plugins/LocalMultimodalLLM/Source/ThirdParty/LlamaCpp'
    $Same = $true
    foreach ($Line in Get-Content -LiteralPath "$Stage/ArtifactHashes.sha256") {
        if ($Line -notmatch '^([0-9a-fA-F]{64})  (.+)$') { throw 'Malformed staged artifact hash.' }
        $Expected = $matches[1]
        $Target = Join-Path $Destination $matches[2]
        if (-not (Test-Path -LiteralPath $Target -PathType Leaf) -or
            (Get-FileHash -LiteralPath $Target -Algorithm SHA256).Hash -ne $Expected) { $Same = $false; break }
    }
    if ($Same) {
        Write-Host 'Matching artifacts are already installed; no extra copy or rollback created.'
        return
    }
    $ExistingBackups = @(Get-ChildItem -LiteralPath $NativeRoot -Directory -Filter 'backup-*')
    if ($ExistingBackups.Count) {
        throw "One rollback is already retained. Review it before installing another ABI set: $($ExistingBackups.FullName -join ', ')"
    }
    $Backup = Join-Path $NativeRoot ('backup-' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
    New-Item -ItemType Directory -Path $Backup | Out-Null
    $Installed = [Collections.Generic.List[string]]::new()
    $Moved = [Collections.Generic.List[string]]::new()
    try {
        foreach ($Entry in @('Include', 'Lib', 'Bin', 'LICENSE', 'Version.txt', 'ArtifactHashes.sha256')) {
            $Target = Join-Path $Destination $Entry
            if (Test-Path -LiteralPath $Target) {
                Move-Item -LiteralPath $Target -Destination $Backup
                $Moved.Add($Entry)
            }
            $Installed.Add($Entry)
            Copy-Item -LiteralPath (Join-Path $Stage $Entry) -Destination $Destination -Recurse
        }
    } catch {
        $Failed = Join-Path $Backup 'failed-install'
        New-Item -ItemType Directory -Path $Failed | Out-Null
        foreach ($Entry in $Installed) {
            $Target = Join-Path $Destination $Entry
            if (Test-Path -LiteralPath $Target) { Move-Item -LiteralPath $Target -Destination $Failed }
        }
        foreach ($Entry in $Moved) { Move-Item -LiteralPath (Join-Path $Backup $Entry) -Destination $Destination }
        throw
    }
    Write-Host "Installed matching artifact set. Rollback retained at $Backup"
}
if ($ReuseWorkspaceFrom) {
    Write-Host "Staged matching artifact set at $Stage (verify and promote the complete candidate separately)."
} else {
    Write-Host "Staged matching artifact set at $Stage (use -Install after closing Unreal)."
}
} finally {
    & subst "${Drive}:" /D
}
