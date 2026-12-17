[CmdletBinding()]
param(
    [string]$ProjectRoot,
    [string]$OutputDirectory,
    [string]$VersionLabel,
    [ValidateSet("5.8", "5.9")]
    [string]$EngineVersion
)

$ErrorActionPreference = "Stop"
$pluginRoot = Split-Path -Parent $PSScriptRoot
if ([string]::IsNullOrWhiteSpace($ProjectRoot)) {
    $ProjectRoot = (Resolve-Path (Join-Path $pluginRoot "..\..")).Path
}
$pluginName = "LocalMultimodalLLMMetaHuman"
$descriptor = Get-Content -LiteralPath (Join-Path $pluginRoot "$pluginName.uplugin") -Raw -Encoding UTF8 | ConvertFrom-Json
if (-not $EngineVersion) { $EngineVersion = ([version]$descriptor.EngineVersion).ToString(2) }
if ([string]::IsNullOrWhiteSpace($VersionLabel)) {
    $VersionLabel = "$($descriptor.VersionName)-UE$EngineVersion"
} elseif ($VersionLabel -match 'UE(\d+\.\d+)' -and $Matches[1] -ne $EngineVersion) {
    throw "VersionLabel disagrees with target engine $EngineVersion"
}
if ([string]::IsNullOrWhiteSpace($OutputDirectory)) {
    $OutputDirectory = Join-Path $ProjectRoot "Saved\Releases\Supplementary-$VersionLabel"
}
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)
$archiveName = "LocalMultimodalLLM-$VersionLabel-MetaHuman-LiveLink-Bridge-Win64.zip"
$stageRoot = Join-Path $OutputDirectory "MetaHumanBridgeStage"
$stagePlugin = Join-Path $stageRoot "Plugins\$pluginName"
$archivePath = Join-Path $OutputDirectory $archiveName

New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null
if (Test-Path -LiteralPath $stageRoot) {
    Remove-Item -LiteralPath $stageRoot -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $stagePlugin | Out-Null

$excludedDirectories = @("Binaries", "Intermediate", "Saved")
Get-ChildItem -LiteralPath $pluginRoot -Force | Where-Object {
    $_.Name -notin $excludedDirectories
} | ForEach-Object {
    Copy-Item -LiteralPath $_.FullName -Destination $stagePlugin -Recurse -Force
}

if ($descriptor.EngineVersion -ne "$EngineVersion.0") {
    $descriptor.EngineVersion = "$EngineVersion.0"
    [IO.File]::WriteAllText((Join-Path $stagePlugin "$pluginName.uplugin"), ($descriptor | ConvertTo-Json -Depth 32), [Text.UTF8Encoding]::new($false))
}

foreach ($noticeFile in @("LICENSE", "NOTICE")) {
    $source = Join-Path $ProjectRoot $noticeFile
    if (-not (Test-Path -LiteralPath $source)) {
        throw "Required repository notice is missing: $source"
    }
    Copy-Item -LiteralPath $source -Destination (Join-Path $stagePlugin $noticeFile) -Force
}

$forbidden = Get-ChildItem -LiteralPath $stagePlugin -Recurse -Force | Where-Object {
    $_.PSIsContainer -and $_.Name -in $excludedDirectories
}
if ($forbidden) {
    throw "Generated directories leaked into the staged companion package."
}

if (Test-Path -LiteralPath $archivePath) {
    Remove-Item -LiteralPath $archivePath -Force
}
Compress-Archive -LiteralPath (Join-Path $stageRoot "Plugins") -DestinationPath $archivePath -CompressionLevel Optimal
$hash = (Get-FileHash -Algorithm SHA256 -LiteralPath $archivePath).Hash.ToLowerInvariant()
$hashPath = "$archivePath.sha256"
Set-Content -LiteralPath $hashPath -Encoding ascii -Value "$hash  $archiveName"

Write-Host "Created $archivePath"
Write-Host "SHA-256 $hash"
