#requires -Version 7.0
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Engine
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false

$Engine = (Resolve-Path -LiteralPath $Engine).ProviderPath
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$coordinator = Join-Path $repo 'scripts/task-execution.ps1'
$continuity = Join-Path $repo 'scripts/task-continuity.ps1'
$pwsh = (Get-Process -Id $PID).Path
$tempDirectory = [IO.Path]::GetTempPath()
if ($IsWindows) { $tempDirectory = (Get-Item -LiteralPath $tempDirectory).FullName }
$temp = [IO.Path]::TrimEndingDirectorySeparator([IO.Path]::GetFullPath($tempDirectory))
$root = Join-Path $temp ('execution-test-' + [guid]::NewGuid().ToString('N'))
$fixture = Join-Path $root 'fixture-management'
$bindingsFile = Join-Path $root 'bindings.json'
$rulesWorktree = Join-Path $root 'rules'
$consumerWorktree = Join-Path $root 'consumer'
$first = 'FIX-PREREQUISITE'
$dependent = 'FIX-DEPENDENT'

function Assert-True([bool]$Condition, [string]$Message) {
    if (-not $Condition) { throw $Message }
}

function Invoke-Native([string]$Executable, [string[]]$Arguments) {
    $output = (& $Executable @Arguments 2>&1 | ForEach-Object { "$_" }) -join "`n"
    @{ ExitCode = $LASTEXITCODE; Output = $output }
}

function Invoke-FixtureGit([string]$Worktree, [string[]]$GitArgs) {
    $arguments = @('-C', $Worktree, '-c', "core.hooksPath=$root/absent-hooks", '-c', 'core.autocrlf=false',
        '-c', 'commit.gpgsign=false', '-c', 'core.fsmonitor=false') + $GitArgs
    $process = Invoke-Native git $arguments
    if ($process.ExitCode -ne 0) { throw "Fixture Git $($GitArgs[0]) failed. $($process.Output)" }
    $process.Output
}

function Initialize-Worktree([string]$Worktree, [string]$Name) {
    [void][IO.Directory]::CreateDirectory((Join-Path $Worktree 'src'))
    $null = Invoke-FixtureGit $Worktree @('init', '--quiet', '--template=', '-b', 'main')
    $null = Invoke-FixtureGit $Worktree @('remote', 'add', 'origin', "https://fixture.invalid/$Name")
    [IO.File]::WriteAllText((Join-Path $Worktree '.gitignore'), "/.cirnet/`n")
    [IO.File]::WriteAllText((Join-Path $Worktree 'src/implementation.txt'), "pending`n")
    $null = Invoke-FixtureGit $Worktree @('add', '--', '.gitignore', 'src/implementation.txt')
    $null = Invoke-FixtureGit $Worktree @('-c', 'user.name=CIRNET Fixture', '-c', 'user.email=fixture@example.invalid',
        'commit', '--quiet', '-m', "Seed synthetic $Name execution fixture")
    Invoke-FixtureGit $Worktree @('rev-parse', 'HEAD')
}

function Invoke-Task([string[]]$Command, [string]$ExpectedError = '') {
    $process = Invoke-Native $Engine (@('--json', '--fixture', $fixture) + $Command)
    if ($ExpectedError) {
        Assert-True ($process.ExitCode -eq 2 -and $process.Output -like "*$ExpectedError*") (
            "Expected Phase 3 rejection containing '$ExpectedError'. $($process.Output)")
        return
    }
    if ($process.ExitCode -ne 0) {
        $operation = if ($Command[0] -ceq 'apply') { "apply $($Command[2])" } else { $Command[0] }
        throw "Phase 3 $operation failed. $($process.Output)"
    }
    $process.Output | ConvertFrom-Json -AsHashtable
}

function Get-Sha256([string]$Text) {
    [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData([Text.Encoding]::UTF8.GetBytes($Text))).ToLowerInvariant()
}

function Add-Change($Changes, [string]$Kind, [string]$Path, [string]$OldDigest, [string]$Content) {
    $inputFile = Join-Path $root ('change-' + [guid]::NewGuid().ToString('N') + '.txt')
    [IO.File]::WriteAllText($inputFile, $Content)
    $Changes.AddRange([string[]]@($Kind, $Path, $OldDigest, $inputFile))
}

function Set-FixtureLifecycle([string]$TaskId, [string]$NewStatus, [string]$Evidence = '') {
    $task = Invoke-Task @('task', $TaskId)
    $revision = $task.revision
    Assert-True ($task.authority -ceq 'synthetic-fixture-only' -and $revision -cmatch '^[0-9a-f]{64}$') 'Unexpected owner transaction store.'
    $files = Join-Path $fixture "generations/$revision/files"
    $taskPath = $task.result.source.path
    $oldText = [IO.File]::ReadAllText((Join-Path $files $taskPath))
    $newText = $oldText.Replace("- Status: $($task.result.status)`n", "- Status: $NewStatus`n")
    Assert-True ((Get-Sha256 $oldText) -ceq $task.result.source.sha256 -and $oldText -cne $newText) (
        "Unexpected task bytes for $TaskId.")

    $approvalPath = "receipts/$TaskId.approval"
    $approval = [IO.File]::ReadAllText((Join-Path $files $approvalPath))
    $scopeHash = [regex]::Match($approval, '(?m)^scope-sha256=([a-f0-9]{64})$').Groups[1].Value
    Assert-True ($scopeHash.Length -eq 64) "Missing approved scope for $TaskId."
    $newHash = Get-Sha256 $newText
    $changes = [Collections.Generic.List[string]]::new()
    Add-Change $changes 'transition' $taskPath $task.result.source.sha256 $newText
    Add-Change $changes 'edit' $approvalPath (Get-Sha256 $approval) (
        "cirnet-fixture-scope-v1`nid=$TaskId`nsha256=$newHash`nscope-sha256=$scopeHash`n")
    $evidencePath = "evidence/$TaskId.txt"
    if ($NewStatus -ceq 'IN_REVIEW') {
        Assert-True ($Evidence.Length -gt 0) 'Review requires observed fixture evidence.'
        Add-Change $changes 'create' $evidencePath 'none' $Evidence
    }
    elseif ($NewStatus -ceq 'COMPLETED') {
        Invoke-Task (@('preview', $revision) + $changes.ToArray()) 'owner acceptance'
        $evidenceHash = Get-Sha256 ([IO.File]::ReadAllText((Join-Path $files $evidencePath)))
        Add-Change $changes 'create' "receipts/$TaskId.acceptance" 'none' (
            "cirnet-fixture-acceptance-v1`nid=$TaskId`nsha256=$newHash`nscope-sha256=$scopeHash`nevidence-sha256=$evidenceHash`n")
    }

    $ownerId = "$($TaskId.ToLowerInvariant())-$($NewStatus.ToLowerInvariant().Replace('_', '-'))"
    $preview = Invoke-Task (@('preview', $revision) + $changes.ToArray())
    $apply = @('apply', $revision, $ownerId) + $changes.ToArray()
    Invoke-Task $apply 'approval receipt is missing'
    # The harness acts as the synthetic owner outside the coordinator boundary.
    [IO.File]::WriteAllText((Join-Path $fixture "owner-approvals/$ownerId.txt"), $preview.result.requiredOwnerReceiptBytes)
    $applied = Invoke-Task $apply
    $replayed = Invoke-Task $apply
    Assert-True (-not $applied.result.alreadyApplied -and $replayed.result.alreadyApplied -and
        $applied.revision -ceq $replayed.revision -and $applied.revision -cne $revision) (
        "The synthetic owner transaction for $TaskId did not apply exactly once.")
}

function Invoke-Execution([string]$Action, [string]$Family = 'codex', [switch]$Blocked, [string]$Reason = '', [switch]$Cancel, [switch]$ConfirmStopped) {
    $arguments = @('-NoLogo', '-NoProfile', '-NonInteractive', '-File', $coordinator, '-Action', $Action,
        '-Engine', $Engine, '-Fixture', $fixture, '-BindingsFile', $bindingsFile, '-AgentFamily', $Family)
    if ($Cancel) { $arguments += '-Cancel' }
    if ($ConfirmStopped) { $arguments += '-ConfirmStopped' }
    $process = Invoke-Native $pwsh $arguments
    try { $response = $process.Output | ConvertFrom-Json -AsHashtable }
    catch { throw "Execution $Action ($Family) returned invalid JSON. $($process.Output)" }
    Assert-True ($response.schemaVersion -eq 1 -and $null -ne $response.result) 'Missing execution output schema.'
    if ($Blocked) {
        Assert-True ($process.ExitCode -eq 2 -and $response.result.state -ceq 'blocked' -and $response.result.reason -and
            $response.result.reason -like "*$Reason*") (
            "Expected $Action ($Family) to block. $($process.Output)")
    }
    elseif ($process.ExitCode -ne 0) { throw "Execution $Action ($Family) failed. $($process.Output)" }
    $response
}

function Grant-FixtureExecution($Prepared) {
    $path = [IO.Path]::GetFullPath($Prepared.result.receiptPath)
    $approvalDirectory = Join-Path $fixture 'owner-approvals'
    Assert-True ([IO.Path]::GetDirectoryName($path) -ceq $approvalDirectory -and
        -not [IO.File]::Exists($path) -and $Prepared.result.receipt) 'Unexpected execution receipt proposal.'
    $content = $Prepared.result.receipt | ConvertFrom-Json -AsHashtable
    Assert-True ($content.authority -ceq 'synthetic-fixture-execution' -and $content.taskId -ceq $Prepared.result.taskId -and
        $content.managementRevision -ceq $Prepared.managementRevision -and $content.contextSha256 -ceq $Prepared.result.contextSha256 -and
        $content.contextSha256 -cmatch '^[a-f0-9]{64}$') 'The authorization receipt did not bind the selected execution context.'
    [IO.File]::WriteAllText($path, $Prepared.result.receipt)
    $path
}

function Get-VerificationEvidence([string]$Worktree, [string]$TaskId, [string]$CheckpointId) {
    $report = & $continuity status -Repository $Worktree -TaskId $TaskId.ToLowerInvariant() -AgentFamily codex `
        -RelatedRoot @{'cirnet-rules' = $repo}
    $checks = @($report.Checks | Where-Object Kind -CEQ 'test')
    Assert-True ($LASTEXITCODE -eq 0 -and $report.CheckpointId -ceq $CheckpointId -and $report.Lifecycle -ceq 'open' -and $report.Git.Matches -and
        $checks.Count -eq 1 -and $checks[0].Status -ceq 'PASS' -and $checks[0].ExitCode -eq 0 -and
        $checks[0].EvidenceOrigin -ceq 'machine-observation') 'Task Continuity did not observe current technical verification.'
    ([ordered]@{
        schemaVersion = 1
        taskId = $TaskId
        checkpointId = $CheckpointId
        checkId = $checks[0].Id
        status = $checks[0].Status
        sourceSha256 = (Get-FileHash -LiteralPath (Join-Path $Worktree 'src/implementation.txt')).Hash.ToLowerInvariant()
    } | ConvertTo-Json -Compress) + "`n"
}

$environment = @{}
try {
    [void][IO.Directory]::CreateDirectory($root)
    $emptyGitConfig = Join-Path $root 'empty-git-config'
    [IO.File]::WriteAllText($emptyGitConfig, '')
    foreach ($name in @('GIT_DIR', 'GIT_COMMON_DIR', 'GIT_WORK_TREE', 'GIT_INDEX_FILE', 'GIT_OBJECT_DIRECTORY',
        'GIT_ALTERNATE_OBJECT_DIRECTORIES', 'GIT_CONFIG', 'GIT_CONFIG_COUNT', 'GIT_CONFIG_PARAMETERS',
        'GIT_CONFIG_NOSYSTEM', 'GIT_CONFIG_GLOBAL', 'CIRNET_LOCAL_STORAGE_ROOT')) {
        $environment[$name] = [Environment]::GetEnvironmentVariable($name)
        Remove-Item -LiteralPath "Env:$name" -ErrorAction SilentlyContinue
    }
    $env:GIT_CONFIG_NOSYSTEM = '1'
    $env:GIT_CONFIG_GLOBAL = $emptyGitConfig

    $rulesRevision = Initialize-Worktree $rulesWorktree 'rules'
    $consumerRevision = Initialize-Worktree $consumerWorktree 'consumer'
    $initialized = Invoke-Native $Engine @('--json', 'fixture-init', $fixture, '--execution-bases', $rulesRevision, $consumerRevision)
    Assert-True ($initialized.ExitCode -eq 0) "Could not initialize the isolated management fixture. $($initialized.Output)"
    $bindings = [ordered]@{
        schemaVersion = 1
        worktrees = [ordered]@{ 'FIX-RULES' = $rulesWorktree; 'FIX-CONSUMER' = $consumerWorktree }
    }
    [IO.File]::WriteAllText($bindingsFile, ($bindings | ConvertTo-Json -Compress))

    $rulesSource = Join-Path $rulesWorktree 'src/implementation.txt'
    $consumerSource = Join-Path $consumerWorktree 'src/implementation.txt'
    $initial = Invoke-Task @('next')
    Assert-True ($initial.result.id -ceq $first -and
        (Invoke-Task @('explain', $dependent)).result.blockers -clike '*lacks verified accepted completion*') (
        'The fixture must start with a ready prerequisite and a blocked dependent.')
    $initialProgress = Invoke-Execution Progress
    Assert-True ($initialProgress.result.nextTask -ceq $first) 'Progress did not select the ready prerequisite.'
    $prepared = Invoke-Execution Prepare
    Assert-True ($prepared.result.taskId -ceq $first) 'Prepare did not select the first approved task.'
    $null = Invoke-Execution Step -Blocked -Reason 'owner receipt is missing'
    Assert-True ([IO.File]::ReadAllText($rulesSource) -ceq "pending`n") (
        'Step changed the fixture before execution approval.')
    $receiptPath = Grant-FixtureExecution $prepared
    Write-Host 'PASS selected the prerequisite and required independent fixture execution authorization'

    [IO.File]::WriteAllText($receiptPath, ($prepared.result.receipt + "invalid`n"))
    $null = Invoke-Execution Step -Blocked -Reason 'owner receipt does not match'
    [IO.File]::WriteAllText($receiptPath, $prepared.result.receipt)
    $null = Invoke-FixtureGit $rulesWorktree @('remote', 'set-url', 'origin', 'https://fixture.invalid/unrelated')
    $null = Invoke-Execution Step -Blocked -Reason 'fixture origin'
    $null = Invoke-FixtureGit $rulesWorktree @('remote', 'set-url', 'origin', 'https://fixture.invalid/rules')
    Import-Module (Join-Path $repo 'scripts/execution/Binding.psm1')
    $locks = Lock-ExecutionWorktrees @($rulesWorktree)
    try { $null = Invoke-Execution Step -Blocked -Reason 'conflicting execution' }
    finally { Unlock-ExecutionWorktrees $locks }
    [IO.File]::WriteAllText($rulesSource, "existing in-scope owner work`n")
    $null = Invoke-Execution Step -Blocked
    Assert-True ([IO.File]::ReadAllText($rulesSource) -ceq "existing in-scope owner work`n") (
        'Step overwrote existing in-scope work before starting.')
    [IO.File]::WriteAllText($rulesSource, "pending`n")
    Write-Host 'PASS rejected changed authorization, a wrong origin, a competing execution and existing in-scope work'

    # Each Step is a separate invocation. Stop after the first edit boundary.
    $edited = Invoke-Execution Step
    $checkpointId = $edited.result.checkpointId
    $taskKey = $edited.result.taskKey
    Assert-True ($edited.result.taskId -ceq $first -and $edited.result.state -ceq 'verification-pending' -and
        $checkpointId -cmatch '^[a-f0-9]{32}$' -and $taskKey -cmatch '^[a-f0-9]{32}$' -and
        $edited.result.contextSha256 -ceq $prepared.result.contextSha256 -and
        [IO.File]::ReadAllText($rulesSource) -ceq "implemented $first`n" -and
        [IO.File]::ReadAllText($consumerSource) -ceq "pending`n") (
        'The first boundary did not implement exactly the authorized prerequisite.')
    $afterEdit = & $continuity status -Repository $rulesWorktree -TaskId $first.ToLowerInvariant() -AgentFamily codex `
        -RelatedRoot @{'cirnet-rules' = $repo}
    Assert-True ($afterEdit.CheckpointId -ceq $checkpointId -and $afterEdit.Git.Matches -and
        @($afterEdit.Checks | Where-Object { $_.Kind -ceq 'test' -and $_.Status -ceq 'PASS' }).Count -eq 0) (
        'The interruption boundary did not preserve an unverified edit in Task Continuity.')
    $cancelled = Invoke-Execution Step -Cancel
    Assert-True ($cancelled.result.state -ceq 'cancelled' -and $cancelled.result.checkpointId -ceq $checkpointId) (
        'Cancellation before verification did not preserve the interrupted checkpoint.')
    $null = Invoke-Execution Step -Family 'claude-code' -Blocked -Reason 'family'
    $pointer = Join-Path $rulesWorktree ".cirnet/tasks/$($first.ToLowerInvariant())/current.json"
    $savedPointer = [IO.File]::ReadAllBytes($pointer)
    [IO.File]::WriteAllText($pointer, '{')
    try {
        $null = Invoke-Execution Step -Blocked
        Assert-True ([IO.File]::ReadAllText($pointer) -ceq '{' -and
            [IO.File]::ReadAllText($rulesSource) -ceq "implemented $first`n") (
            'Recovery overwrote a malformed checkpoint or changed its source.')
    }
    finally { [IO.File]::WriteAllBytes($pointer, $savedPointer) }
    $unexpectedPath = Join-Path $rulesWorktree 'owner-note.txt'
    [IO.File]::WriteAllText($unexpectedPath, "owner work outside approved scope`n")
    $null = Invoke-Execution Step -Blocked
    Assert-True ([IO.File]::ReadAllText($unexpectedPath) -ceq "owner work outside approved scope`n") (
        'Step changed an out-of-scope owner file.')
    [IO.File]::Delete($unexpectedPath)
    [IO.File]::WriteAllText($rulesSource, "unexpected change after implementation`n")
    $null = Invoke-Execution Step -Blocked
    Assert-True ([IO.File]::ReadAllText($rulesSource) -ceq "unexpected change after implementation`n") (
        'Resume overwrote intervening owner work.')
    [IO.File]::WriteAllText($rulesSource, "implemented $first`n")
    Write-Host "PASS interrupted after edit at checkpoint $checkpointId and rejected drift, a malformed checkpoint and cross-family continuation"

    $resume = Invoke-Execution Progress
    $recovered = @($resume.result.tasks | Where-Object taskId -CEQ $first)
    Assert-True ($recovered.Count -eq 1 -and $recovered[0].state -ceq 'verification-pending' -and
        $recovered[0].checkpointId -ceq $checkpointId -and $recovered[0].taskKey -ceq $taskKey) (
        'Progress did not recover the same interrupted checkpoint.')
    # An unchanged timestamp after the next Step rules out replay of the fixed write.
    [IO.File]::SetLastWriteTimeUtc($rulesSource, [DateTime]::new(2021, 1, 1, 0, 0, 0, [DateTimeKind]::Utc))
    $editTimestamp = [IO.File]::GetLastWriteTimeUtc($rulesSource)
    $verified = Invoke-Execution Step
    Assert-True ($verified.result.taskId -ceq $first -and $verified.result.taskKey -ceq $taskKey -and
        $verified.result.state -ceq 'awaiting-review' -and [IO.File]::GetLastWriteTimeUtc($rulesSource) -eq $editTimestamp) (
        'Resume did not reuse the checkpoint and skip the completed edit.')
    $firstEvidence = Get-VerificationEvidence $rulesWorktree $first $verified.result.checkpointId
    $firstProgress = Invoke-Execution Progress
    $firstProjection = @($firstProgress.result.tasks | Where-Object taskId -CEQ $first)
    Assert-True ($firstProjection.Count -eq 1 -and $firstProjection[0].state -ceq 'awaiting-review') (
        'Progress did not retain the prerequisite awaiting owner review.')
    $observedTest = @($firstProjection[0].evidence | Where-Object id -CEQ 'fixture-verification')
    Assert-True ($observedTest.Count -eq 1 -and $observedTest[0].status -ceq 'PASS' -and
        $firstProjection[0].freshness -ceq 'current' -and $observedTest[0].exitCode -eq 0) (
        'Progress did not project fresh machine verification while holding for owner review.')
    $repeatProgress = Invoke-Execution Progress
    Assert-True (($firstProgress | ConvertTo-Json -Depth 32 -Compress) -ceq
        ($repeatProgress | ConvertTo-Json -Depth 32 -Compress)) 'Progress was not reproducible from unchanged observations.'
    [IO.File]::WriteAllText($rulesSource, "changed after verification`n")
    try {
        $drifted = Invoke-Execution Progress
        $driftedTask = @($drifted.result.tasks | Where-Object taskId -CEQ $first)
        Assert-True ($driftedTask.Count -eq 1 -and $driftedTask[0].state -ceq 'blocked' -and $driftedTask[0].freshness -ceq 'stale') (
            'Progress did not invalidate verification for changed source.')
    }
    finally { [IO.File]::WriteAllText($rulesSource, "implemented $first`n") }
    $reviewHold = Invoke-Execution Step
    Assert-True ($reviewHold.result.state -ceq 'awaiting-review' -and $reviewHold.result.checkpointId -ceq $verified.result.checkpointId -and
        (Invoke-Task @('next')).result.id -ceq $first -and [IO.File]::ReadAllText($consumerSource) -ceq "pending`n") (
        'The coordinator crossed the owner review boundary.')
    Write-Host 'PASS recovered the interrupted checkpoint, skipped the edit, verified source and awaited review'

    Set-FixtureLifecycle $first 'IN_PROGRESS'
    Set-FixtureLifecycle $first 'IN_REVIEW' $firstEvidence
    Assert-True ($null -eq (Invoke-Task @('next')).result -and
        (Invoke-Task @('explain', $dependent)).result.blockers -clike '*lacks verified accepted completion*') (
        'Technical submission unlocked the dependent before synthetic owner acceptance.')
    Assert-True ((Invoke-Execution Step).result.state -ceq 'awaiting-review' -and
        [IO.File]::ReadAllText($consumerSource) -ceq "pending`n") 'The dependent became selectable before owner acceptance.'
    Set-FixtureLifecycle $first 'COMPLETED'
    Assert-True ((Invoke-Task @('task', $first)).result.accepted -and
        (Invoke-Task @('next')).result.id -ceq $dependent) 'Phase 3 acceptance did not unlock the dependent.'

    $nextProgress = Invoke-Execution Progress
    Assert-True ($nextProgress.result.nextTask -ceq $dependent -and
        @($nextProgress.result.tasks | Where-Object { $_.taskId -ceq $first -and $_.state -ceq 'accepted' }).Count -eq 1) (
        'Progress did not preserve first-task acceptance and select the dependent.')
    $next = Invoke-Execution Prepare
    Assert-True ($next.result.taskId -ceq $dependent) 'Prepare did not follow Task Engine selection after owner acceptance.'
    $null = Grant-FixtureExecution $next
    $nextEdit = Invoke-Execution Step
    Assert-True ($nextEdit.result.taskId -ceq $dependent -and $nextEdit.result.state -ceq 'verification-pending' -and
        $nextEdit.result.taskKey -cne $taskKey -and [IO.File]::ReadAllText($consumerSource) -ceq "implemented $dependent`n") (
        'The dependent did not execute on its own bound worktree.')
    $activePointer = Join-Path $consumerWorktree ".cirnet/tasks/$($dependent.ToLowerInvariant())/current.json"
    $previousPointer = Join-Path ([IO.Path]::GetDirectoryName($activePointer)) 'previous.json'
    # Recreate the precise interruption window with the genuine pre-observation
    # pointer written by Task Continuity, leaving the actual edited bytes in place.
    [IO.File]::WriteAllBytes($activePointer, [IO.File]::ReadAllBytes($previousPointer))
    $unfinished = & $continuity status -Repository $consumerWorktree -TaskId $dependent.ToLowerInvariant() `
        -AgentFamily codex -RelatedRoot @{'cirnet-rules' = $repo}
    Assert-True (@($unfinished.Checks | Where-Object Phase -CEQ 'running').Count -eq 1 -and
        !$unfinished.Git.Matches) 'Expected the genuine pre-observation checkpoint after the edit.'
    $null = Invoke-Execution Reconcile -Blocked -Reason 'confirm'
    $reconciled = Invoke-Execution Reconcile -ConfirmStopped
    Assert-True ($reconciled.result.state -ceq 'verification-pending' -and
        $reconciled.result.taskKey -ceq $nextEdit.result.taskKey) 'A stopped exact edit did not reconcile against the same task.'
    $reconciledStatus = & $continuity status -Repository $consumerWorktree -TaskId $dependent.ToLowerInvariant() `
        -AgentFamily codex -RelatedRoot @{'cirnet-rules' = $repo}
    Assert-True (@($reconciledStatus.Checks | Where-Object {
        $_.Id -ceq 'fixture-implementation' -and $_.Phase -ceq 'interrupted' -and $_.Status -cne 'PASS'
    }).Count -eq 1) 'Recovery must not fabricate a passing process observation.'
    Write-Host 'PASS reconciled the pre-observation checkpoint without replay or a fabricated exit'
    $nextVerified = Invoke-Execution Step
    Assert-True ($nextVerified.result.state -ceq 'awaiting-review' -and
        $nextVerified.result.taskKey -ceq $nextEdit.result.taskKey) 'Dependent verification did not hold for review.'
    $nextEvidence = Get-VerificationEvidence $consumerWorktree $dependent $nextVerified.result.checkpointId
    Set-FixtureLifecycle $dependent 'IN_PROGRESS'
    Set-FixtureLifecycle $dependent 'IN_REVIEW' $nextEvidence
    Set-FixtureLifecycle $dependent 'COMPLETED'
    Write-Host 'PASS separate Phase 3 owner acceptance unlocked the dependent on its bound repository'

    $complete = Invoke-Execution Progress
    $idle = Invoke-Execution Step
    Assert-True ($null -eq $complete.result.nextTask -and $null -eq (Invoke-Task @('next')).result -and
        @($complete.result.tasks | Where-Object state -CEQ 'accepted').Count -eq 2 -and $idle.result.state -ceq 'no-work' -and
        $null -eq $idle.result.taskId -and $idle.result.nextAction -ceq 'stop') (
        'The coordinator did not stop after both fixture tasks were accepted.')
    Assert-True ((Invoke-FixtureGit $rulesWorktree @('rev-parse', 'HEAD')) -ceq $rulesRevision -and
        (Invoke-FixtureGit $consumerWorktree @('rev-parse', 'HEAD')) -ceq $consumerRevision -and
        (Invoke-FixtureGit $rulesWorktree @('status', '--porcelain')) -ceq ' M src/implementation.txt' -and
        (Invoke-FixtureGit $consumerWorktree @('status', '--porcelain')) -ceq ' M src/implementation.txt') (
        'The fixture changed a pinned revision or modified paths outside its scope.')
    Write-Host 'PASS no eligible work remained after both tasks were independently accepted'
}
finally {
    foreach ($name in $environment.Keys) {
        if ($null -eq $environment[$name]) {
            Remove-Item -LiteralPath "Env:$name" -ErrorAction SilentlyContinue
        }
        else { [Environment]::SetEnvironmentVariable($name, $environment[$name]) }
    }
    if ([IO.Directory]::Exists($root)) {
        $resolved = (Resolve-Path -LiteralPath $root).ProviderPath
        $attributes = [IO.File]::GetAttributes($resolved)
        if ([IO.Path]::GetDirectoryName($resolved) -cne $temp -or
            [IO.Path]::GetFileName($resolved) -cnotmatch '^execution-test-[a-f0-9]{32}$' -or
            ($attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw 'Unexpected synthetic execution fixture cleanup path.'
        }
        Remove-Item -LiteralPath $resolved -Recurse -Force
    }
}
exit 0
