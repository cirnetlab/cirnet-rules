#requires -Version 7.0
[CmdletBinding(SupportsShouldProcess, DefaultParameterSetName = 'Toolkit')]
param(
    [Parameter(Mandatory)][string]$Backup,
    [Parameter(Mandatory, ParameterSetName = 'Toolkit')][ValidateSet('Codex', 'Claude', 'Antigravity')][string]$Agent,
    [Parameter(ParameterSetName = 'Toolkit')][string]$HomeRoot,
    [Parameter(ParameterSetName = 'Toolkit')][string]$CodexHome,
    [Parameter(Mandatory, ParameterSetName = 'Operational')][switch]$Operational,
    [Parameter(Mandatory, ParameterSetName = 'Operational')][string]$InstallRoot,
    [switch]$Apply,
    [switch]$RecoverInterrupted,
    [ValidateRange(1, 300)][int]$LockTimeoutSeconds = 10
)

$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'distribution/InstallSupport.psm1')
$guard = $null
try {
    if ($Apply -and -not $WhatIfPreference) { $guard = Enter-CirnetInstallGuard -TimeoutSeconds $LockTimeoutSeconds }
    $layout = if ($Operational) { Get-CirnetOperationalLayout -InstallRoot $InstallRoot }
        else { Get-CirnetInstallLayout -Agent $Agent -HomeRoot $HomeRoot -CodexHome $CodexHome }
    $plan = Get-CirnetRestorePlan -Layout $layout -Backup $Backup -RecoverInterrupted:$RecoverInterrupted
    $action = if ($RecoverInterrupted) { 'recover interrupted transaction' } else { 'restore' }
    Show-CirnetInstallPlan -Plan $plan -Action $action
    if ($Apply -and $PSCmdlet.ShouldProcess($layout.Home, "$action CIRNET for $($layout.Agent)")) {
        Save-CirnetRestore -Plan $plan -RecoverInterrupted:$RecoverInterrupted
        if ($RecoverInterrupted) { Write-Host "Verified pre-install file contents for $Backup" }
        else { Write-Host "Restored files recorded in $Backup" }
    } else {
        Write-Host 'Preview complete. No files changed.'
    }
} finally {
    if ($guard) {
        $guard.ReleaseMutex()
        $guard.Dispose()
    }
}
