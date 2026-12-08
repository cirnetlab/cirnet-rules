#requires -Version 7.0
[CmdletBinding(SupportsShouldProcess, DefaultParameterSetName = 'Toolkit')]
param(
    [Parameter(Mandatory)][string]$Source,
    [Parameter(Mandatory, ParameterSetName = 'Toolkit')][ValidateSet('Codex', 'Claude', 'Antigravity')][string]$Agent,
    [Parameter(ParameterSetName = 'Toolkit')][string]$HomeRoot,
    [Parameter(ParameterSetName = 'Toolkit')][string]$CodexHome,
    [Parameter(ParameterSetName = 'Toolkit')][AllowEmptyCollection()][string[]]$Skills,
    [Parameter(Mandatory, ParameterSetName = 'Operational')][switch]$Operational,
    [Parameter(Mandatory, ParameterSetName = 'Operational')][string]$InstallRoot,
    [Parameter(Mandatory, ParameterSetName = 'Operational')][string]$ManifestSha256,
    [switch]$Apply,
    [ValidateRange(1, 300)][int]$LockTimeoutSeconds = 10
)

$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'distribution/InstallSupport.psm1')
$guard = $null
try {
    if ($Apply -and -not $WhatIfPreference) { $guard = Enter-CirnetInstallGuard -TimeoutSeconds $LockTimeoutSeconds }
    if ($Operational) {
        $layout = Get-CirnetOperationalLayout -InstallRoot $InstallRoot
        $plan = Get-CirnetOperationalInstallPlan -Source $Source -ManifestSha256 $ManifestSha256 -Layout $layout -CheckPending:($null -ne $guard)
    } else {
        $layout = Get-CirnetInstallLayout -Agent $Agent -HomeRoot $HomeRoot -CodexHome $CodexHome
        $plan = Get-CirnetInstallPlan -Source $Source -Layout $layout -Skills $Skills -CheckPending:($null -ne $guard)
    }
    $changes = @($plan.Entries | Where-Object { $_.BeforeHash -cne $_.AfterHash })
    Show-CirnetInstallPlan -Plan $plan -Action 'install'
    if ($changes.Count -eq 0) {
        if ($Operational) { Write-Host 'The selected operational package is already installed.' }
        else { Write-Host 'The selected rules and skills are already installed.' }
    } elseif ($Apply -and $PSCmdlet.ShouldProcess($layout.Home, "Install CIRNET for $($layout.Agent)")) {
        Save-CirnetInstall -Plan $plan -Changes $changes
    } else {
        Write-Host 'Preview complete. No files changed.'
    }
} finally {
    if ($guard) {
        $guard.ReleaseMutex()
        $guard.Dispose()
    }
}
