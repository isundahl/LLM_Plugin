# Shared, read-only preflight for large maintainer operations. Never deletes data.
function Get-MaintainerStorageUsage {
    param([Parameter(Mandatory = $true)][string]$Workspace)
    $root = [IO.Path]::GetFullPath($Workspace)
    foreach ($group in @(
        @{ Name = 'Git LFS temporary'; Paths = @('.git/lfs/tmp'); Limit = 2GB },
        @{ Name = 'Native build workspaces'; Paths = @('Saved/NativeArtifacts', 'Saved/Native'); Limit = 12GB },
        @{ Name = 'Release/validation staging'; Paths = @('Saved/Release', 'Saved/Releases', 'Saved/ReleaseAudit', 'Saved/Validation', 'Saved/ReleaseValidation', 'Saved/FabCompileFix'); Limit = 20GB }
    )) {
        [int64]$bytes = 0
        foreach ($relative in $group.Paths) {
            $path = Join-Path $root $relative
            if (Test-Path -LiteralPath $path) {
                $sum = (Get-ChildItem -LiteralPath $path -Recurse -File -Force -ErrorAction Stop | Measure-Object Length -Sum).Sum
                if ($null -ne $sum) { $bytes += [int64]$sum }
            }
        }
        [pscustomobject]@{ Category = $group.Name; Bytes = $bytes; LimitBytes = [int64]$group.Limit }
    }
}

function Get-MaintainerVolumeFreeBytes {
    param([Parameter(Mandatory = $true)][string]$Path)
    # DriveInfo works in Windows PowerShell 5.1 even when its PSDrive.Free is
    # unavailable. Resolve a real filesystem path before querying the volume.
    $resolved = (Resolve-Path -LiteralPath $Path).ProviderPath
    return [IO.DriveInfo]::new([IO.Path]::GetPathRoot($resolved)).AvailableFreeSpace
}

function Assert-MaintainerStorageBudget {
    param(
        [Parameter(Mandatory = $true)][string]$Workspace,
        [Parameter(Mandatory = $true)][string]$OutputPath,
        [int64]$RequiredAdditionalBytes = 0
    )
    if ($RequiredAdditionalBytes -lt 0) { throw 'Additional storage estimate cannot be negative.' }
    foreach ($usage in Get-MaintainerStorageUsage -Workspace $Workspace) {
        if ($usage.Bytes -gt $usage.LimitBytes) {
            throw ('Storage guard: {0} is {1:N2} GiB (budget {2:N0} GiB). Review stale output before continuing; nothing was deleted.' -f $usage.Category, ($usage.Bytes / 1GB), ($usage.LimitBytes / 1GB))
        }
    }
    # Use the output volume, not necessarily the checkout volume.
    $ancestor = [IO.Path]::GetFullPath($OutputPath)
    while (-not (Test-Path -LiteralPath $ancestor)) {
        $parent = Split-Path -Parent $ancestor
        if (-not $parent -or $parent -eq $ancestor) { throw "Cannot resolve output volume: $OutputPath" }
        $ancestor = $parent
    }
    $freeBytes = Get-MaintainerVolumeFreeBytes -Path $ancestor
    $reserve = 20GB
    if ($freeBytes -lt ($reserve + $RequiredAdditionalBytes)) {
        throw ('Storage guard: {0:N2} GiB free; operation needs {1:N2} GiB plus a 20 GiB safety reserve.' -f ($freeBytes / 1GB), ($RequiredAdditionalBytes / 1GB))
    }
}
