#requires -Version 7.0
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot '../shared/Bundle.psm1')
Import-Module (Join-Path $PSScriptRoot '../continuity/Repository.psm1')
$rulesCheckout = (Get-Item -LiteralPath (Join-Path $PSScriptRoot '../..')).FullName
$continuity = Join-Path $PSScriptRoot '../task-continuity.ps1'

function Get-ExecutionCheckpointArgs($Repository, [string]$Id, [string]$Family) {
    @{
        Repository = $Repository.root
        CheckpointRoot = Resolve-CirnetPath $Repository.root '.cirnet/tasks'
        TaskId = $Id.ToLowerInvariant()
        AgentFamily = $Family
        RelatedRoot = @{ 'cirnet-rules' = $rulesCheckout }
    }
}

function Read-ExecutionCheckpoint($ContinuityArgs, [switch]$Continue, [switch]$VerifyReconciledEdit) {
    $store = Resolve-CirnetPath $ContinuityArgs.CheckpointRoot $ContinuityArgs.TaskId
    if (![IO.Directory]::Exists($store)) { return }
    $found = & $continuity bootstrap @ContinuityArgs -ConfirmScope
    if ($null -eq $found.PSObject.Properties['IntegrityStatus'] -or $found.IntegrityStatus -cne 'PASS') {
        throw 'Existing checkpoint is damaged or incompatible with the selected agent family or worktree.'
    }
    if ($Continue) {
        $resumed = & $continuity bootstrap @ContinuityArgs -ConfirmScope -ConfirmContinuation -ExpectedCheckpointId $found.CheckpointId
        if ($null -eq $resumed.PSObject.Properties['CanContinue']) {
            throw 'Task Continuity could not resume the exact current checkpoint.'
        }
        if (!$resumed.CanContinue) {
            # A reconciled edit remains NOT_RUN because no exit was observed.
            # Only verification of those exact bytes can use corrective readiness.
            $interrupted = @($resumed.Checks | Where-Object {
                $_.Id -ceq 'fixture-implementation' -and $_.Kind -ceq 'edit' -and
                $_.Phase -ceq 'interrupted' -and $_.Reason -ceq 'operator-confirmed-stopped'
            })
            if (!$VerifyReconciledEdit -or !$resumed.CanCorrect -or $interrupted.Count -ne 1) {
                throw 'Task Continuity could not resume the exact current checkpoint.'
            }
        }
        return $resumed
    }
    $found
}

function New-ExecutionCheckpoint($ContinuityArgs, $Context, $Delivery, [string]$ManagementRevision) {
    $root = $ContinuityArgs.Repository
    $inputRoot = Resolve-CirnetPath $root ('.cirnet/execution-input-' + [guid]::NewGuid().ToString('N'))
    $null = [IO.Directory]::CreateDirectory($inputRoot)
    $taskPath = Join-Path $inputRoot 'task.md'
    $progressPath = Join-Path $inputRoot 'progress.md'
    $criteriaPath = Join-Path $inputRoot 'criteria.json'
    $referencesPath = Join-Path $inputRoot 'references.json'
    $task = @"
# Controlled fixture task $($Context.task.id)

## Original Task

Task: $($Context.task.id)
Management revision: $ManagementRevision
Record SHA-256: $($Context.task.source.sha256)
Execution requirements SHA-256: $($Context.task.executionSha256)
Scope SHA-256: $($Context.scopeSha256)
Execution context SHA-256: $($Delivery.digest)
Task Engine SHA-256: $($Delivery.engineDigest)
Fixture handler SHA-256: $($Delivery.handlerDigest)

## Objectives

$($Context.objective)

## Acceptance Criteria

- AC-01 Observe the authorized synthetic edit and verify its exact result.

## Architecture & Rules

Use the native Task Engine and Task Continuity. The pinned execution context owns the references.

## Scope & Authorization

The fixture owner authorizes one controlled edit to src/implementation.txt at worktree revision $($Delivery.revision).

## Plans & Specs

Resolve the exact plan, specification, requirements, constraints and stop conditions through the pinned context.
"@
    $progress = @'
# Synthetic execution

## Completed Work

Validated the task, exact worktree and owner receipt.

## Pending Work

Observe the authorized implementation and verify its result.

## Decisions & Blockers

The fixture owner separately authorizes acceptance. Each step has one attempt.

## Next Action

Apply the next permitted step using this checkpoint.

## Re-verification

Use the pinned context and current machine results.
'@
    try {
        [IO.File]::WriteAllText($taskPath,$task)
        [IO.File]::WriteAllText($progressPath,$progress)
        [IO.File]::WriteAllText($criteriaPath,'[{"id":"ac-01","checks":["fixture-verification"]}]')
        $rulesHead = Get-ContinuityHead (Get-ContinuityRepository $rulesCheckout)
        $references = @{
            relatedRepositories=@(@{id='cirnet-rules';revision=$rulesHead;access='read'})
            documents=@(
                @{repository='cirnet-rules';kind='architecture';path='en/policies/architecture.md'}
                @{repository='cirnet-rules';kind='rules';path='en/rules/coding.md'}
            )
        }
        [IO.File]::WriteAllText($referencesPath, (ConvertTo-Json -InputObject $references -Depth 6 -Compress))
        & $continuity save @ContinuityArgs -ConfirmScope -TaskFile $taskPath -ProgressFile $progressPath `
            -AcceptanceFile $criteriaPath -ReferencesFile $referencesPath
    }
    finally {
        foreach ($path in $taskPath,$progressPath,$criteriaPath,$referencesPath) { [IO.File]::Delete($path) }
        [IO.Directory]::Delete($inputRoot)
    }
}

function Test-ExecutionMeasurement($Check, [string]$ContextDigest) {
    if ($Check.Id -cnotin @('fixture-implementation','fixture-verification')) { return $false }
    $kind = if ($Check.Id -ceq 'fixture-implementation') { 'edit' } else { 'test' }
    $action = if ($kind -ceq 'edit') { 'Implement' } else { 'Verify' }
    $handler = Join-Path $PSScriptRoot 'FixtureStep.ps1'
    $shell = Join-Path $PSHOME ($IsWindows ? 'pwsh.exe' : 'pwsh')
    $record = $Check.Evidence
    if ($Check.Kind -cne $kind -or $Check.EvidenceOrigin -cne 'machine-observation' -or
        $record.executable -cne $shell -or $record.toolPath -cne $shell -or
        $record.toolSha256 -cne (Get-CirnetHash $shell) -or
        $record.arguments.Count -ne 10) { return $false }
    $expected = @('-NoProfile','-NonInteractive','-File',$handler,'-Action',$action,
        '-ContextBase64',$record.arguments[7],'-ContextSha256',$ContextDigest)
    if (($record.arguments -join [char]0) -cne ($expected -join [char]0)) { return $false }
    try {
        $bytes = [Convert]::FromBase64String($record.arguments[7])
        return $bytes.Length -le 10000 -and (Get-CirnetPayloadHash $bytes) -ceq $ContextDigest
    }
    catch { return $false }
}

function Get-ExecutionProgressRow($Task, $Checkpoint, [string]$EngineDigest) {
    $state = $Task.state
    $reason = $Task.blockers -join ' '
    $freshness = 'unobserved'
    $checks = @()
    if ($Checkpoint) {
        $contextDigest = [regex]::Match($Checkpoint.Task, '(?m)^Execution context SHA-256: ([a-f0-9]{64})\r?$').Groups[1].Value
        $checks = @($Checkpoint.Checks | Sort-Object Id -CaseSensitive | ForEach-Object {
            $bound = Test-ExecutionMeasurement $_ $contextDigest
            [ordered]@{
                id=$_.Id; status=if ($bound) { $_.Status } else { 'NOT_RUN' }
                phase=$_.Phase; exitCode=$_.ExitCode; reason=if ($bound) { $_.Reason } else { 'measurement-binding-mismatch' }
            }
        })
        $edit = $checks | Where-Object id -CEQ 'fixture-implementation'
        $verify = $checks | Where-Object id -CEQ 'fixture-verification'
        $sameScope = $Checkpoint.Task.Contains("Scope SHA-256: $($Task.scopeSha256)") -and
            $Checkpoint.Task.Contains("Execution requirements SHA-256: $($Task.executionSha256)") -and
            $Checkpoint.Task.Contains("Task Engine SHA-256: $EngineDigest") -and
            $Checkpoint.Task.Contains("Fixture handler SHA-256: $(Get-CirnetHash (Join-Path $PSScriptRoot 'FixtureStep.ps1'))")
        $freshness = if ($sameScope -and $Checkpoint.Git.Matches -and !$Checkpoint.ReferenceProblems.Count -and !$Checkpoint.RecoveredPrevious) {
            'current'
        } else { 'stale' }
        if ($freshness -ceq 'stale') {
            $state = 'blocked'
            $reason = 'Checkpoint source or references changed. Reconcile the worktree before continuing.'
        }
        elseif (@($checks | Where-Object phase -CEQ 'running').Count) {
            $state = 'interrupted'
            $reason = 'A controlled step lacks a confirmed result. Reconcile the stopped process through Task Continuity.'
        }
        elseif ($verify -and $verify.status -ceq 'PASS' -and $verify.phase -ceq 'finished' -and $verify.exitCode -eq 0) {
            $state = 'awaiting-review'
            $reason = 'Current technical verification passed. A separate owner acceptance is required.'
        }
        elseif ($verify) {
            $state = 'verification-failed'
            $reason = 'Verification did not pass. No automatic retry is authorized.'
        }
        elseif ($edit -and $edit.status -ceq 'PASS' -and $edit.phase -ceq 'finished' -and $edit.exitCode -eq 0) {
            $state = 'verification-pending'
            $reason = 'The approved edit was observed. Resume this checkpoint to verify.'
        }
        elseif ($edit -and $edit.phase -ceq 'interrupted' -and $edit.reason -ceq 'operator-confirmed-stopped') {
            $state = 'verification-pending'
            $reason = 'The owner reconciled the interrupted edit. Verify the exact resulting fixture bytes without replay.'
        }
        elseif ($edit) {
            $state = 'interrupted'
            $reason = 'Implementation has no current successful observation. Reconcile before retry.'
        }
    }
    if ($Task.accepted) { $state = 'accepted'; $reason = 'Accepted by the separate management record.' }
    elseif ($Task.state -ceq 'cancelled') { $state = 'cancelled'; $reason = 'Cancelled in the management record.' }
    [ordered]@{
        taskId=$Task.id; plan=$Task.plan; milestone=$Task.milestone; canonicalState=$Task.state; state=$state
        taskSha256=$Task.source.sha256; scopeSha256=$Task.scopeSha256; accepted=$Task.accepted
        checkpointId=if ($Checkpoint) { $Checkpoint.CheckpointId } else { $null }
        taskKey=if ($Checkpoint) { $Checkpoint.TaskKey } else { $null }
        freshness=$freshness; evidence=$checks; reason=$reason
    }
}

function Get-ExecutionProgressSummaries($Rows, [string]$Key) {
    $Rows | Where-Object { $_[$Key] } | Group-Object { $_[$Key] } -CaseSensitive | Sort-Object Name -CaseSensitive |
        ForEach-Object {
            [ordered]@{
                id=$_.Name; total=$_.Count
                accepted=@($_.Group | Where-Object accepted).Count
                technicallyVerified=@($_.Group | Where-Object {
                    $_.freshness -ceq 'current' -and @($_.evidence | Where-Object { $_.id -ceq 'fixture-verification' -and $_.status -ceq 'PASS' }).Count
                }).Count
                awaitingReview=@($_.Group | Where-Object state -CEQ 'awaiting-review').Count
            }
        }
}

Export-ModuleMember -Function Get-ExecutionCheckpointArgs, Read-ExecutionCheckpoint, New-ExecutionCheckpoint,
    Get-ExecutionProgressRow, Get-ExecutionProgressSummaries
