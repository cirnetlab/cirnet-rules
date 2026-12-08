#requires -Version 7.2
param(
    [Parameter(Mandatory)][string]$Engine,
    [string]$Repository = (Resolve-Path "$PSScriptRoot/../..").Path,
    [string]$Profile
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$revision = (git -C $Repository rev-parse HEAD).Trim()
$bridge = Join-Path $PSScriptRoot '../read-core.ps1'
$pwsh = (Get-Process -Id $PID).Path
$arguments = @('-NoProfile','-NonInteractive','-File',$bridge,
    '-Repository',$Repository,'-Revision',$revision,'-Engine',$Engine)
if ($Profile) { $arguments += @('-Profile',$Profile) }
function Read-Dashboard([string]$Query, [string]$Record = '') {
    $selection = @('-Query',$Query)
    if ($Record) { $selection += @('-Record',$Record) }
    $response = & $pwsh @arguments @selection | ConvertFrom-Json -AsHashtable -Depth 48
    if ($LASTEXITCODE -ne 0 -or $response.schemaVersion -ne 1 -or
        $response.repository -cne $Repository -or $response.revision -cne $revision -or
        $response.mode -cne 'actual' -or $response.query -cne $Query -or $response.record -cne $Record) {
        throw "Dashboard response identity mismatch for $Query."
    }
    $response.sections
}

$overview = Read-Dashboard Overview
$validation = $overview | Where-Object id -CEQ 'Validation'
if ($validation.status -cne 'PASS' -or $validation.data.result.taskCount -lt 1) { throw 'Actual task summary missing.' }
$task = Read-Dashboard Task NV-010
if ($task[0].data.result.task.id -cne 'NV-010' -or $task[1].data.text -notmatch 'Acceptance criteria') {
    throw 'Pinned task detail or verified source content missing.'
}
$archive = Read-Dashboard Archive
if (!($archive.data | Where-Object path -CEQ 'decisions/dec-008.md')) { throw 'Imported decision missing.' }
$unknown = Read-Dashboard Task NV-999
if (!$unknown -or ($unknown | Where-Object status -CNE 'BLOCKED')) { throw 'Unavailable task escaped the read boundary.' }
$invalid = Read-Dashboard Task '../AGENTS.md'
if (!$invalid -or ($invalid | Where-Object status -CNE 'BLOCKED')) { throw 'Traversal argument was accepted.' }
foreach ($query in 'Step','Execute','save','publish') {
    & $pwsh @arguments -Query $query 2>$null
    if ($LASTEXITCODE -eq 0) { throw "Dashboard exposed a write operation ($query)." }
}
'PASS actual committed records, task detail, import index, blocked input and read-only operation list'
exit 0
