#requires -Version 7.0
[CmdletBinding(DefaultParameterSetName = 'Toolkit')]
param(
    [Parameter(Mandatory)][string]$Source,
    [Parameter(Mandatory, ParameterSetName = 'Toolkit')][ValidateSet('Codex', 'Claude', 'Antigravity')][string]$Agent,
    [Parameter(ParameterSetName = 'Toolkit')][string]$HomeRoot,
    [Parameter(ParameterSetName = 'Toolkit')][string]$CodexHome,
    [Parameter(ParameterSetName = 'Toolkit')][AllowEmptyCollection()][string[]]$Skills,
    [Parameter(Mandatory, ParameterSetName = 'Operational')][switch]$Operational,
    [Parameter(Mandatory, ParameterSetName = 'Operational')][string]$InstallRoot,
    [Parameter(Mandatory, ParameterSetName = 'Operational')][string]$ManifestSha256
)

$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'distribution/InstallSupport.psm1')
if ($Operational) {
    $layout = Get-CirnetOperationalLayout -InstallRoot $InstallRoot
    $plan = Get-CirnetOperationalInstallPlan -Source $Source -ManifestSha256 $ManifestSha256 -Layout $layout -CheckPending
} else {
    $layout = Get-CirnetInstallLayout -Agent $Agent -HomeRoot $HomeRoot -CodexHome $CodexHome
    $plan = Get-CirnetInstallPlan -Source $Source -Layout $layout -Skills $Skills
}
Show-CirnetInstallPlan -Plan $plan -Action 'verify'
$differences = @($plan.Entries | Where-Object { $_.BeforeHash -cne $_.AfterHash })
if ($differences.Count -ne 0) {
    throw ('Installation differs from the selected bundle: ' + ($differences.Path -join ', '))
}
if ($Operational) { Write-Host 'Verified installed operational files, ownership, and component identities.' }
else { Write-Host 'Verified selected installed files, hashes, and references. Client loading was not tested.' }
