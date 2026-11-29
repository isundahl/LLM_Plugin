param([string]$Workspace = (Join-Path $PSScriptRoot '../../..'))
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'MaintainerStorage.ps1')
$Workspace = (Resolve-Path -LiteralPath $Workspace).Path
Get-MaintainerStorageUsage -Workspace $Workspace | Select-Object Category,
    @{Name='GiB'; Expression={[Math]::Round($_.Bytes / 1GB, 2)}},
    @{Name='BudgetGiB'; Expression={$_.LimitBytes / 1GB}} | Format-Table -AutoSize
Assert-MaintainerStorageBudget -Workspace $Workspace -OutputPath $Workspace
Write-Host 'Storage preflight passed. No files were copied, moved, or deleted.'
