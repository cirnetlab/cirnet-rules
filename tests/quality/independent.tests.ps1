#requires -Version 7.2
[CmdletBinding()]
param([Parameter(Mandatory)][string]$Engine)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false

$repo = (Get-Item -LiteralPath (Join-Path $PSScriptRoot '../..')).FullName
$entry = Join-Path $repo 'scripts/run-verification.ps1'
if (![IO.File]::Exists($entry)) { throw 'Independent verification entrypoint is missing.' }
$revision = (& git -C $repo rev-parse HEAD).Trim()
$temp = [IO.Path]::TrimEndingDirectorySeparator((Get-Item -LiteralPath ([IO.Path]::GetTempPath())).FullName)
$testRoot = Join-Path $temp ('civ-' + [guid]::NewGuid().ToString('N').Substring(0, 12))
$storage = Join-Path $testRoot 'runs'
$shell = Join-Path $PSHOME ($IsWindows ? 'pwsh.exe' : 'pwsh')

function Assert-Test([bool]$Condition, [string]$Message) {
    if (!$Condition) { throw $Message }
}

function New-TestArguments([string]$Action, $Request, [string]$Compiler, [string]$Repository, [string]$Commit) {
    $requestPath = Join-Path $testRoot ([guid]::NewGuid().ToString('N') + '.json')
    [IO.File]::WriteAllText($requestPath, (ConvertTo-Json -InputObject $Request -Compress))
    $arguments = @('-NoProfile', '-NonInteractive', '-File', $entry, '-Action', $Action, '-Repository', $Repository,
        '-Revision', $Commit, '-RequestFile', $requestPath, '-StorageRoot', $storage)
    if ($Compiler) { $arguments += @('-Engine', $Compiler) }
    return ,$arguments
}

function Verification([string]$Action, $Request = @{}, [string]$Compiler = $Engine,
    [string]$Repository = $repo, [string]$Commit = $revision) {
    $arguments = New-TestArguments $Action $Request $Compiler $Repository $Commit
    $output = & $shell @arguments 2>&1
    $exitCode = $LASTEXITCODE
    try { $response = ($output -join [char]10) | ConvertFrom-Json -AsHashtable -ErrorAction Stop }
    catch { throw "Invalid $Action response (exit $exitCode): $($output -join ' ')" }
    Assert-Test ($response.schemaVersion -eq 1) 'Unexpected independent verification schema.'
    $expected = switch ($response.status) {
        'PASS' { 0 }; 'FAIL' { 1 }; 'BLOCKED' { 2 }; 'NOT_RUN' { 3 }; 'CANCELLED' { 4 }
        default { throw "Unexpected $Action verdict '$($response.status)'." }
    }
    Assert-Test ($exitCode -eq $expected) "Unexpected $Action exit code $exitCode."
    $response
}

function New-AuthorizedRequest($Preview) {
    @{
        checkId = $Preview.checkId; fingerprint = $Preview.fingerprint
        authorized = $true; runId = [guid]::NewGuid().ToString('N')
    }
}

function New-FailureRepository {
    Import-Module (Join-Path $repo 'scripts/continuity/Repository.psm1')
    $root = Join-Path $testRoot 'failed-check'
    [void][IO.Directory]::CreateDirectory((Join-Path $root 'hooks'))
    [void][IO.Directory]::CreateDirectory((Join-Path $root 'tests'))
    foreach ($path in @('hooks/architecture.rs', 'hooks/changelog.rs', 'hooks/check_docs.rs', 'hooks/context.rs',
        'hooks/document_hygiene.rs', 'hooks/markdown.rs', 'hooks/sha256.rs', 'tests/check_docs.rs')) {
        $source = Invoke-ContinuityGit $repo @('show', ('{0}:{1}' -f $revision, $path)) -RawOutput
        [IO.File]::WriteAllBytes((Join-Path $root $path), $source.Bytes)
    }
    $tests = Join-Path $root 'tests/check_docs.rs'
    $failure = @'
#[test]
fn intentional_owner_failure() { panic!("expected failing check"); }
'@
    [IO.File]::AppendAllText($tests, [Environment]::NewLine + $failure + [Environment]::NewLine)
    $null = & git -C $root init --quiet --template=
    if ($LASTEXITCODE -ne 0) { throw 'Cannot initialize the isolated failure fixture.' }
    $null = & git -C $root -c core.autocrlf=false -c core.safecrlf=false add -- .
    if ($LASTEXITCODE -ne 0) { throw 'Cannot stage the isolated failure fixture.' }
    $gitArguments = @('-C', $root, '-c', 'commit.gpgsign=false', '-c', 'user.name=CIRNET Test Fixture',
        '-c', 'user.email=fixture@example.invalid', 'commit', '--quiet', '--no-verify', '-m', 'Intentional failing native test')
    $null = & git @gitArguments
    if ($LASTEXITCODE -ne 0) { throw 'Cannot commit the isolated failure fixture.' }
    return @{ repository = $root; revision = (& git -C $root rev-parse HEAD).Trim() }
}

[void][IO.Directory]::CreateDirectory($testRoot)
try {
    $discovery = Verification 'Discover' @{} ''
    Assert-Test ($discovery.status -eq 'PASS' -and
        ($discovery.result.capabilities | Where-Object id -eq 'rust-test').availability -eq 'BLOCKED' -and
        ($discovery.result.capabilities | Where-Object id -eq 'vitest').integration -eq 'fixture-only') 'Discovery confused native availability and fixture integration.'
    $discovery = Verification 'Discover'
    Assert-Test (($discovery.result.capabilities | Where-Object id -eq 'rust-benchmark').availability -eq 'AVAILABLE') 'The reviewed compiler was not discovered.'
    Assert-Test ((Verification 'Preview' @{checkId = 'rust-test'} '').status -eq 'BLOCKED') 'Missing compiler was treated as executable.'
    Assert-Test ((Verification 'Preview' @{checkId = 'rust-test'; arguments = @('--anything')}).status -eq 'BLOCKED') 'Generic arguments were accepted.'
    Assert-Test ((Verification -Action 'Preview' -Request @{checkId = 'rust-test'} -Commit 'HEAD').status -eq 'BLOCKED') 'A symbolic revision was accepted.'
    $preview = (Verification 'Preview' @{checkId = 'rust-test'}).result
    Assert-Test ($preview.fingerprint -cmatch '^[a-f0-9]{64}$' -and $preview.commands.Count -eq 4 -and
        $preview.revision -ceq $revision -and -not [IO.Directory]::Exists($storage)) 'Preview did not produce a stable read-only command plan.'
    $request = New-AuthorizedRequest $preview
    $request.authorized = $false
    Assert-Test ((Verification 'Run' $request).status -eq 'BLOCKED') 'Execution accepted the missing authorization.'
    $request.authorized = $true
    $request.fingerprint = '0' * 64
    Assert-Test ((Verification 'Run' $request).status -eq 'BLOCKED') 'Execution accepted a stale fingerprint.'
    $request.fingerprint = $preview.fingerprint
    $check = Verification 'Run' $request
    Assert-Test ($check.status -eq 'PASS' -and $check.result.counts.passed -gt 0 -and
        $check.result.state -eq 'Finished' -and [IO.File]::Exists($check.result.reportPath)) "Real software test did not pass: $($check | ConvertTo-Json -Compress -Depth 12)"
    $lateCancel = Verification 'Cancel' @{runId = $check.result.runId}
    Assert-Test ($lateCancel.status -eq 'PASS' -and $lateCancel.result.state -eq 'Finished') 'Late cancellation changed a published result.'
    $testStep = $check.result.steps[-1]
    Assert-Test ($testStep.stdout.sha256 -cmatch '^[a-f0-9]{64}$' -and [IO.File]::Exists($testStep.stdout.path)) 'An executed check did not retain its bounded logs and digest.'
    Assert-Test ((Verification 'Run' $request).status -eq 'BLOCKED') 'A run ID was reused.'

    $preview = (Verification 'Preview' @{checkId = 'rust-benchmark'}).result
    $measurement = Verification 'Run' (New-AuthorizedRequest $preview)
    Assert-Test ($measurement.status -eq 'PASS' -and $measurement.result.benchmark.sampleCount -eq 5 -and
        @($measurement.result.benchmark.samplesMs | Where-Object { $_ -gt 0 }).Count -eq 5) "Real software benchmark did not measure five bounded samples: $($measurement['reason'])"
    $second = Verification 'Run' (New-AuthorizedRequest $preview)
    $comparison = Verification 'Compare' @{runId = $second.result.runId; baselineRunId = $measurement.result.runId}
    Assert-Test ($comparison.status -eq 'PASS' -and $comparison.result.compatible -and $null -ne $comparison.result.deltaMs) 'Compatible software measurements did not compare.'
    Assert-Test ((Verification 'Compare' @{runId = $check.result.runId; baselineRunId = $second.result.runId}).status -eq 'BLOCKED') 'Comparison accepted a non-benchmark run.'
    $export = Verification 'Export' @{runId = $measurement.result.runId}
    Assert-Test ($export.result.report.runId -ceq $measurement.result.runId) 'Export did not return the persisted report.'

    $fixture = New-FailureRepository
    $failedPreview = (Verification 'Preview' @{checkId = 'rust-test'} $Engine $fixture.repository $fixture.revision).result
    $failed = Verification 'Run' (New-AuthorizedRequest $failedPreview) $Engine $fixture.repository $fixture.revision
    Assert-Test ($failed.status -eq 'FAIL' -and $failed.result.counts.failed -eq 1) "Real failing test did not report a failed case: $($failed['reason'])"

    $request = New-AuthorizedRequest $preview
    $arguments = New-TestArguments 'Run' $request $Engine $repo $revision
    $processInfo = [Diagnostics.ProcessStartInfo]::new($shell)
    $processInfo.UseShellExecute = $false
    $processInfo.RedirectStandardOutput = $true
    foreach ($argument in $arguments) { $processInfo.ArgumentList.Add($argument) }
    $process = [Diagnostics.Process]::Start($processInfo)
    try {
        $output = $process.StandardOutput.ReadToEndAsync()
        $runDirectory = Join-Path $storage $request.runId
        $stopwatch = [Diagnostics.Stopwatch]::StartNew()
        while (![IO.File]::Exists((Join-Path $runDirectory 'status.json')) -and !$process.HasExited -and $stopwatch.Elapsed.TotalSeconds -lt 25) {
            Start-Sleep -Milliseconds 25
        }
        $running = Verification 'Status' @{runId = $request.runId}
        Assert-Test ($running.status -eq 'NOT_RUN' -and $running.result.state -in @('Running', 'Cancelling')) 'Active verification progress was not available.'
        $cancel = Verification 'Cancel' @{runId = $request.runId}
        Assert-Test ($cancel.status -eq 'NOT_RUN' -and $cancel.result.state -eq 'Cancelling') 'Cancellation acknowledgment was inaccurate.'
        Assert-Test ($process.WaitForExit(30000)) 'Cancellation did not stop the operation in time.'
        $cancelled = $output.GetAwaiter().GetResult() | ConvertFrom-Json -AsHashtable
        Assert-Test ($process.ExitCode -eq 4 -and $cancelled.status -eq 'CANCELLED' -and $null -eq $cancelled.result.benchmark) 'Cancelled measurement was reported as complete.'
    }
    finally { $process.Dispose() }

    $history = Verification 'History'
    Assert-Test ($history.result.runs.Count -eq 4 -and @($history.result.runs | Where-Object status -eq 'CANCELLED').Count -eq 1) 'History did not retain exactly the selected repository runs.'
    "Native test passed $($check.result.counts.passed) cases."
    "Native benchmark measured $($measurement.result.benchmark.sampleCount) samples with median $($measurement.result.benchmark.medianMs) ms."
    'Independent verification contract tests passed.'
}
finally {
    $resolved = Get-Item -LiteralPath $testRoot
    if ($resolved.Parent.FullName -ne $temp -or $resolved.Name -notmatch '^civ-[a-f0-9]{12}$' -or
        $resolved.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Unsafe isolated test cleanup path.' }
    Remove-Item -Recurse -Force -LiteralPath $resolved.FullName
}

exit 0
