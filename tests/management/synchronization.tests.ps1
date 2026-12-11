#requires -Version 7.0
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$manager = Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) 'scripts/development-plan.ps1'
$pwsh = (Get-Process -Id $PID).Path
$fixture = Join-Path (Get-Item -LiteralPath ([IO.Path]::GetTempPath())).FullName ('planning-sync-' + [guid]::NewGuid().ToString('N'))
$author = Join-Path $fixture 'author'
$reader = Join-Path $fixture 'reader'
$remote = Join-Path $fixture 'remote.git'
$publicationRef = 'refs/heads/cirnet-planning'
$trackingRef = 'refs/remotes/origin/cirnet-planning'
$ledgerPath = 'management/development-plans.json'

function Assert-True([bool]$Condition, [string]$Message) {
    if (-not $Condition) { throw $Message }
}

function Invoke-FixtureGit([string]$Root, [string[]]$GitArgs) {
    $output = & git -C $Root -c user.name=Fixture -c user.email=fixture@example.invalid -c core.autocrlf=false @GitArgs
    if ($LASTEXITCODE -ne 0) { throw "Fixture Git failed ($($GitArgs[0]))." }
    $output
}

function Invoke-Plan([string]$Root, [string]$Action, $Request = $null, [string]$Status = 'PASS') {
    $arguments = @('-NoProfile', '-NonInteractive', '-File', $manager, '-Action', $Action, '-Repository', $Root, '-Isolated')
    $output = if ($null -eq $Request) { & $pwsh @arguments }
    else { $Request | ConvertTo-Json -Depth 15 -Compress | & $pwsh @arguments }
    $exitCode = $LASTEXITCODE
    $reply = $output | ConvertFrom-Json -AsHashtable
    Assert-True ($reply.status -ceq $Status) "Expected $Action $Status, got $output."
    $expectedCode = @{ PASS = 0; BLOCKED = 2; FAIL = 1 }[$Status]
    Assert-True ($exitCode -eq $expectedCode) "$Action exit code disagreed with its status."
    $reply
}

try {
    foreach ($directory in @($author, $reader, $remote)) {
        [void][IO.Directory]::CreateDirectory($directory)
    }
    foreach ($worktree in @($author, $reader)) {
        Invoke-FixtureGit $worktree @('init', '--quiet', '--template=', '-b', 'main')
        Invoke-FixtureGit $worktree @('config', '--local', 'user.name', 'Fixture')
        Invoke-FixtureGit $worktree @('config', '--local', 'user.email', 'fixture@example.invalid')
        Invoke-FixtureGit $worktree @('commit', '--quiet', '--allow-empty', '-m', 'fixture base')
    }
    Invoke-FixtureGit $remote @('init', '--quiet', '--bare', '--template=', '-b', 'main')
    $head = Invoke-FixtureGit $author @('rev-parse', 'HEAD')
    Assert-True ((Invoke-Plan $author SyncStatus).result.state -ceq 'local') 'An originless empty ledger was not local.'

    $record = @{
        id = 'reviewed'; kind = 'plan'; title = 'Initial plan'; status = 'approved'
        repository = 'fixture'; revision = $head; paths = @('src')
        acceptanceCriteria = @(@{ id = 'check'; text = 'Inspect fixture output' })
    }
    $current = (Invoke-Plan $author List).result
    $current = (Invoke-Plan $author Save @{ basis = $current.basis; confirmOwner = $true; record = $record }).result
    $record.title = 'Revised plan'
    $current = (Invoke-Plan $author Save @{ basis = $current.basis; confirmOwner = $true; record = $record }).result
    $entry = @{
        id = 'actual-run'; summary = 'The agent inspected the fixture.'; status = 'verified'
        changes = @('Reviewed result'); repositoryRevision = $head
        evidence = @(@{
            criterionId = 'check'; observation = 'Observed successful result'; result = 'PASS'
            artifact = 'local-only.log'; sha256 = 'a' * 64
        })
    }
    $current = (Invoke-Plan $author RecordProgress @{ id = 'reviewed'; basis = $current.basis; entry = $entry }).result
    $draft = @{ id = 'local-draft'; kind = 'plan'; title = 'Unpublished draft' }
    $current = (Invoke-Plan $author Save @{ basis = $current.basis; confirmOwner = $true; record = $draft }).result
    [IO.File]::WriteAllText((Join-Path $author 'unrelated.txt'), 'Keep this in the original index only.')
    [IO.File]::WriteAllText((Join-Path $author 'local-only.log'), 'Keep this evidence local.')
    Invoke-FixtureGit $author @('add', '--', 'unrelated.txt')
    $staged = Invoke-FixtureGit $author @('ls-files', '--stage')
    $stagedLedgerBytes = [IO.File]::ReadAllText((Join-Path $author $ledgerPath))

    $status = (Invoke-Plan $author SyncStatus).result
    Assert-True ($status.state -ceq 'modified' -and $status.canCommit -and $status.pendingRecordIds.Count -eq 2) 'Pending record changes were not visible.'
    $review = (Invoke-Plan $author PreviewPublication @{ operation = 'commit'; recordIds = @('reviewed') }).result
    Assert-True ($review.recordIds.Count -eq 1 -and $review.recordIds[0] -ceq 'reviewed' -and
        $review.changes[0].revisionCount -eq 2 -and $review.changes[0].progressCount -eq 1) 'The commit preview did not show exact pending scope.'
    $authorization = @{ operation = 'commit'; recordIds = @('reviewed'); fingerprint = $review.fingerprint }
    Invoke-Plan $author Publish $authorization BLOCKED | Out-Null
    $authorization.confirmOwner = $true
    $authorization.recordIds = @('local-draft')
    Invoke-Plan $author Publish $authorization BLOCKED | Out-Null
    $authorization.recordIds = @('reviewed')
    $prepared = (Invoke-Plan $author Publish $authorization).result.committedRevision
    Assert-True ($prepared -match '^[a-f0-9]{40}$') 'The publication did not report a prepared commit.'
    Assert-True ((Invoke-FixtureGit $author @('rev-parse', 'HEAD')) -ceq $head) 'Preparing publication modified the working branch.'
    Assert-True ((Invoke-FixtureGit $author @('ls-files', '--stage')) -ceq $staged) 'Preparing publication modified the original index.'
    Assert-True ([IO.File]::ReadAllText((Join-Path $author $ledgerPath)) -ceq $stagedLedgerBytes) 'The local ledger lost unselected work.'
    Assert-True ((Invoke-FixtureGit $author @('ls-tree', '-r', '--name-only', $prepared)) -ceq $ledgerPath) 'The commit contains an unrelated path.'
    $status = (Invoke-Plan $author SyncStatus).result
    Assert-True ($status.pendingRecordIds.Count -eq 1 -and $status.pendingRecordIds[0] -ceq 'local-draft') 'Pending scope did not retain the unselected draft.'
    Invoke-Plan $author Export @{ publishedRevision = $prepared } BLOCKED | Out-Null

    Invoke-FixtureGit $author @('remote', 'add', 'origin', $remote)
    $pushReview = (Invoke-Plan $author PreviewPublication @{ operation = 'push' }).result
    Assert-True ($pushReview.destination -ceq $publicationRef -and $pushReview.committedRevision -ceq $prepared) 'Push preview did not bind the prepared snapshot and destination.'
    $push = @{ operation = 'push'; fingerprint = $pushReview.fingerprint }
    Invoke-Plan $author Publish $push BLOCKED | Out-Null
    $push.confirmOwner = $true
    $published = (Invoke-Plan $author Publish $push).result.publishedRevision
    Assert-True ($published -ceq $prepared -and (Invoke-FixtureGit $remote @('rev-parse', $publicationRef)) -ceq $published) 'The isolated remote did not receive the exact snapshot.'
    Assert-True ((Invoke-FixtureGit $remote @('for-each-ref', '--format=%(refname)')) -ceq $publicationRef) 'The push changed a ref outside publication scope.'

    $bundle = Join-Path $fixture 'published.bundle'
    Invoke-FixtureGit $remote @('bundle', 'create', $bundle, $publicationRef)
    Invoke-FixtureGit $reader @('bundle', 'unbundle', $bundle) | Out-Null
    Invoke-FixtureGit $reader @('remote', 'add', 'origin', $remote)
    Invoke-FixtureGit $reader @('update-ref', $trackingRef, $published)
    Assert-True ((Invoke-Plan $reader SyncStatus).result.state -ceq 'published') 'A reader with a tracked publication did not see the published state.'
    $listed = (Invoke-Plan $reader List @{ publishedRevision = $published }).result
    $context = (Invoke-Plan $reader Context @{ id = 'reviewed'; publishedRevision = $published }).result
    $export = (Invoke-Plan $reader Export @{ publishedRevision = $published }).result
    Assert-True ($listed.records.Count -eq 1 -and $context.record.title -ceq 'Revised plan' -and
        $context.history.Count -eq 1 -and $context.history[0].record.title -ceq 'Initial plan' -and
        $context.progress.Count -eq 1 -and $context.progress[0].entry.id -ceq 'actual-run') 'The published reader lost history or progress, or received the unselected draft.'
    Assert-True ($export.authority -ceq 'published-planning' -and $export.publishedRevision -ceq $published -and
        $export.ledger.progress[0].entry.evidence[0].artifact -ceq 'local-only.log' -and
        $context.progress[0].evidence[0].provenance.artifactStatus -ceq 'declared-sha256') 'Evidence reference provenance was lost or treated as remote availability.'
    Assert-True ((Invoke-Plan $reader List).result.records[0].id -ceq 'reviewed') 'Headless authoring read did not see the current shared plan.'

    $draftReview = (Invoke-Plan $author PreviewPublication @{ operation = 'commit'; recordIds = @('local-draft') }).result
    $draftCommit = (Invoke-Plan $author Publish @{
        operation = 'commit'; recordIds = @('local-draft'); fingerprint = $draftReview.fingerprint; confirmOwner = $true
    }).result.committedRevision
    Assert-True ($draftCommit -cne $prepared -and (Invoke-Plan $author SyncStatus).result.state -ceq 'committed') 'A prepared update was not shown as committed.'
    $stale = (Invoke-Plan $author PreviewPublication @{ operation = 'push' }).result
    $competitor = Invoke-FixtureGit $remote @('commit-tree', "$published^{tree}", '-p', $published, '-m', 'Concurrent remote change')
    Invoke-FixtureGit $remote @('update-ref', $publicationRef, $competitor, $published)
    Invoke-Plan $author Publish @{ operation = 'push'; fingerprint = $stale.fingerprint; confirmOwner = $true } BLOCKED | Out-Null
    Assert-True ((Invoke-FixtureGit $remote @('rev-parse', $publicationRef)) -ceq $competitor) 'A stale push overwrote another publisher.'
    Assert-True ((Invoke-Plan $author SyncStatus).result.committedRevision -ceq $draftCommit) 'The rejected push discarded the local candidate.'

    $competingBundle = Join-Path $fixture 'competing.bundle'
    Invoke-FixtureGit $remote @('bundle', 'create', $competingBundle, $publicationRef)
    Invoke-FixtureGit $author @('bundle', 'unbundle', $competingBundle) | Out-Null
    Invoke-FixtureGit $author @('update-ref', $trackingRef, $competitor, $published)
    Assert-True ((Invoke-Plan $author SyncStatus).result.state -ceq 'conflicting') 'Divergent locally known publication refs did not report a conflict.'
    Invoke-Plan $author PreviewPublication @{ operation = 'push' } BLOCKED | Out-Null
}
finally {
    $fixtureRoot = [IO.Path]::GetFullPath($fixture)
    $temporaryRoot = [IO.Path]::TrimEndingDirectorySeparator([IO.Path]::GetFullPath([IO.Path]::GetTempPath()))
    if ([IO.Path]::GetDirectoryName($fixtureRoot) -ieq $temporaryRoot -and
        [IO.Path]::GetFileName($fixtureRoot) -match '^planning-sync-[a-f0-9]{32}$' -and [IO.Directory]::Exists($fixtureRoot)) {
        Remove-Item -LiteralPath $fixtureRoot -Recurse -Force
    }
}
Write-Host 'Planning synchronization tests passed.'
exit 0
