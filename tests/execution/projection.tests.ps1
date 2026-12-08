#requires -Version 7.0
[CmdletBinding()]
param([Parameter(Mandatory)][string]$Engine)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$repo = (Get-Item -LiteralPath (Join-Path $PSScriptRoot '../..')).FullName
$errors = $null
$tokens = $null
$null = [Management.Automation.Language.Parser]::ParseFile((Join-Path $repo 'scripts/task-execution.ps1'),[ref]$tokens,[ref]$errors)
if ($errors.Count) { throw 'Invalid execution coordinator syntax.' }
Import-Module (Join-Path $repo 'scripts/execution/Progress.psm1')
$task = @{id='FIX-PREREQUISITE'; state='ready'; plan='FIX-PLAN'; milestone='FIX-MILESTONE';
    blockers=@(); accepted=$false; source=@{sha256=('4'*64)}; scopeSha256=('a'*64); executionSha256=('b'*64)}
$handlerSha = (Get-FileHash -LiteralPath (Join-Path $repo 'scripts/execution/FixtureStep.ps1')).Hash.ToLowerInvariant()
$engineSha = (Get-FileHash -LiteralPath $Engine).Hash.ToLowerInvariant()
$checkpoint = [pscustomobject]@{
    CheckpointId=('4'*32); TaskKey=('5'*32); Git=@{Matches=$true}; ReferenceProblems=@(); RecoveredPrevious=$false
    Task="Scope SHA-256: $('a'*64)`nExecution requirements SHA-256: $('b'*64)`nTask Engine SHA-256: $engineSha`nFixture handler SHA-256: $handlerSha`nExecution context SHA-256: $('c'*64)"
    Checks=@([pscustomobject]@{Id='fixture-verification'; Kind='test'; EvidenceOrigin='machine-observation';
        Status='PASS'; Phase='finished'; ExitCode=0; Reason=''; Evidence=@{executable='other-tool'}})
}
$row = Get-ExecutionProgressRow $task $checkpoint $engineSha
if ($row.state -ceq 'awaiting-review' -or $row.evidence[0].status -cne 'NOT_RUN' -or
    $row.evidence[0].reason -cne 'measurement-binding-mismatch') {
    throw 'An unrelated check using the reserved ID was incorrectly accepted.'
}
$task.executionSha256 = 'd'*64
$row = Get-ExecutionProgressRow $task $checkpoint $engineSha
if ($row.freshness -cne 'stale' -or $row.state -cne 'blocked') {
    throw 'Changed management requirements did not invalidate execution progress.'
}
Write-Output 'PASS rejected unrelated or stale verification observations.'
