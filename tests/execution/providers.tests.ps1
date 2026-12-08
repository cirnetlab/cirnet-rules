#requires -Version 7.0
param([switch]$ProbeNative)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$providerModule = Import-Module (Join-Path $repo 'scripts/execution/Providers.psm1') -Force -PassThru
$root = [IO.DirectoryInfo]::new($repo).FullName

function Assert-Equal($Expected, $Actual, [string]$Subject) {
    if ($Actual -cne $Expected) { throw "$Subject expected '$Expected', got '$Actual'." }
}

function Get-ProbeContext([string]$Action) {
    $text = @{ schemaVersion = 1; workingDirectory = $root; fixtureAction = $Action } | ConvertTo-Json -Compress
    $bytes = [Text.Encoding]::UTF8.GetBytes($text)
    return @{
        AgentFamily = 'codex'
        WorkingDirectory = $root
        ContextBytes = $bytes
        ContextSha256 = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($bytes)).ToLowerInvariant()
    }
}

$unsupported = Get-CirnetAgentProvider -AgentFamily 'unregistered-agent' -WorkingDirectory $root
Assert-Equal 'unsupported' $unsupported.mode 'Unknown adapter mode'
Assert-Equal 'unsupported' $unsupported.availability 'Unknown adapter availability'
Assert-Equal $false $unsupported.capabilities.controlledExecution 'Unknown adapter execution'
$handoffContext = Get-ProbeContext success
$crossFamily = Invoke-CirnetAgentProvider @handoffContext -CheckpointAgentFamily 'claude-code'
Assert-Equal 'incompatible-handoff' $crossFamily.status 'Cross-family invocation'
Assert-Equal $null $crossFamily.evidence 'Cross-family invocation process evidence'

& $providerModule {
    function script:Find-CirnetProviderApplication { return $null }
}
foreach ($family in @('codex', 'claude-code')) {
    $missing = Get-CirnetAgentProvider -AgentFamily $family -WorkingDirectory $root
    Assert-Equal 'handoff-only' $missing.mode "$family native adapter mode"
    Assert-Equal 'unavailable' $missing.availability "$family missing binary"
    Assert-Equal $true $missing.capabilities.sameFamilyHandoff "$family same-family handoff"
    Assert-Equal $false $missing.capabilities.nativeModelExecution "$family model execution"
    Assert-Equal 0 $missing.probeEvidence.Count "$family missing binary process evidence"
    $handoffContext.AgentFamily = $family
    $missingResult = Invoke-CirnetAgentProvider @handoffContext -CheckpointAgentFamily $family
    Assert-Equal 'provider-unavailable' $missingResult.status "$family missing binary cannot dispatch"
}
Write-Host 'PASS registered family contracts, missing executables, unsupported family and incompatible handoff'

& $providerModule {
    function script:Find-CirnetProviderApplication { return (Join-Path $PSHOME 'stub-claude') }
    function script:Invoke-CirnetControlledProcess($Info, $InputBytes, $TimeoutSeconds, $StdoutLimit, $StderrLimit, $CancellationToken) {
        if ($Info.ArgumentList.Count -ne 1 -or $InputBytes.Count -ne 0 -or $TimeoutSeconds -le 0 -or
            $StdoutLimit -le 0 -or $StderrLimit -le 0) { throw 'The native probe attempted an unexpected dispatch.' }
        $text = switch -CaseSensitive ($Info.ArgumentList[0]) {
            '--version' { '2.3.4 (Claude Code)' }
            '--help' { '--permission-mode --resume --add-dir --print --not-a-flag' }
            default { throw 'The native probe attempted an unexpected argument.' }
        }
        return [pscustomobject]@{
            State = 'Finished'; ExitCode = 0; Stdout = [Text.Encoding]::UTF8.GetBytes($text); Stderr = [byte[]]@()
            StdoutOverflow = $false; StderrOverflow = $false
        }
    }
}
$native = Get-CirnetAgentProvider -AgentFamily 'claude-code' -WorkingDirectory $root
Assert-Equal 'available' $native.availability 'Stub native capability discovery'
Assert-Equal '2.3.4' $native.version 'Stub native version'
Assert-Equal $true $native.capabilities.resumeCliAdvertised 'Stub native resume advertisement'
Assert-Equal '--add-dir,--permission-mode,--resume,--print' ($native.capabilities.advertisedFlags -join ',') 'Stub native filtered capabilities'
Assert-Equal 2 $native.probeEvidence.Count 'Stub native probe evidence'
$nativeResult = Invoke-CirnetAgentProvider @handoffContext -CheckpointAgentFamily 'claude-code'
Assert-Equal 'handoff-required' $nativeResult.status 'Same-family native handoff'
Assert-Equal $handoffContext.ContextSha256 $nativeResult.contextSha256 'Handoff preserved context identity'
Assert-Equal $null $nativeResult.evidence 'Handoff produced no model process evidence'
Write-Host 'PASS stub native capability metadata and handoff-required result'
Import-Module (Join-Path $repo 'scripts/execution/Providers.psm1') -Force

$provider = Get-CirnetAgentProvider -AgentFamily 'codex' -WorkingDirectory $root -Synthetic
Assert-Equal 'synthetic' $provider.mode 'Synthetic provider mode'
Assert-Equal 'fixture-v1' $provider.version 'Synthetic provider version'
Assert-Equal 'available' $provider.availability 'Synthetic provider availability'
Assert-Equal $false $provider.capabilities.nativeModelExecution 'Synthetic model execution'

$cases = [ordered]@{
    success = 'process-exited'
    invalid = 'invalid-output'
    duplicate = 'invalid-output'
    claimed = 'invalid-output'
    wrongDigest = 'invalid-output'
    output = 'output-limit'
    quota = 'quota-exhausted'
    failed = 'process-failed'
    timeout = 'timed-out'
}
$previousTestCredential = [Environment]::GetEnvironmentVariable('CIRNET_PROVIDER_TEST_CREDENTIAL')
try {
    [Environment]::SetEnvironmentVariable('CIRNET_PROVIDER_TEST_CREDENTIAL', 'synthetic-only')
    foreach ($action in $cases.Keys) {
        $context = Get-ProbeContext $action
        $seconds = if ($action -ceq 'timeout') { 2 } else { 10 }
        $observation = Invoke-CirnetAgentProvider @context -Synthetic -TimeoutSeconds $seconds
        Assert-Equal $cases[$action] $observation.status "$action process classification"
        Assert-Equal $root $observation.workingDirectory "$action working directory binding"
        Assert-Equal $context.ContextSha256 $observation.contextSha256 "$action context digest"
        if ($action -ceq 'success') {
            Assert-Equal 0 $observation.exitCode 'Normal exit code'
            if ($observation.evidence.stdoutSha256 -cnotmatch '^[0-9a-f]{64}$' -or $observation.evidence.stdoutBytes -le 0) {
                throw 'Normal exit did not include bounded output evidence.'
            }
        }
        if ($action -ceq 'quota') { Assert-Equal 75 $observation.exitCode 'Reserved fixture quota exit' }
        if ($action -ceq 'output') { Assert-Equal $null $observation.evidence.stdoutSha256 'Overflow excluded partial output' }
        if ($action -ceq 'timeout') { Assert-Equal $null $observation.exitCode 'Timeout excluded a completed exit' }
        if (($observation | ConvertTo-Json -Depth 15) -match 'synthetic.*marker|synthetic-only') {
            throw "$action exposed subprocess output or test credential."
        }
        Write-Host "PASS $action ($($observation.status))"
    }
}
finally { [Environment]::SetEnvironmentVariable('CIRNET_PROVIDER_TEST_CREDENTIAL', $previousTestCredential) }

$badContext = Get-ProbeContext success
$badContext.ContextSha256 = '0' * 64
$result = Invoke-CirnetAgentProvider @badContext -Synthetic
Assert-Equal 'context-mismatch' $result.status 'Invalid context digest'
Assert-Equal $null $result.evidence 'Invalid context produced no subprocess evidence'
Write-Host 'PASS context mismatch stopped before dispatch'

$cancel = [Threading.CancellationTokenSource]::new()
try {
    $context = Get-ProbeContext timeout
    $cancel.CancelAfter([TimeSpan]::FromSeconds(2))
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $result = Invoke-CirnetAgentProvider @context -Synthetic -CancellationToken $cancel.Token -TimeoutSeconds 25
    Assert-Equal 'cancelled' $result.status 'In-flight cancellation'
    Assert-Equal 'Cancelled' $result.evidence.processState 'Controlled process cancellation evidence'
    Assert-Equal $null $result.exitCode 'Cancellation excluded a completed exit'
    if ($clock.Elapsed.TotalSeconds -ge 15) { throw 'Cancelled provider exceeded the cleanup bound.' }
    $result = Invoke-CirnetAgentProvider @context -Synthetic -CancellationToken $cancel.Token
    Assert-Equal 'cancelled' $result.status 'Pre-dispatch cancellation'
    Assert-Equal $null $result.evidence 'Pre-dispatch cancellation produced no subprocess evidence'
    Write-Host 'PASS in-flight and pre-dispatch cancellation'
}
finally { $cancel.Dispose() }

if ($ProbeNative) {
    Import-Module (Join-Path $repo 'scripts/execution/Providers.psm1') -Force
    foreach ($family in @('codex', 'claude-code')) {
        $native = Get-CirnetAgentProvider -AgentFamily $family -WorkingDirectory $root
        Assert-Equal 'handoff-only' $native.mode "$family native execution boundary"
        Assert-Equal $false $native.capabilities.nativeModelExecution "$family native model execution"
        $native | ConvertTo-Json -Depth 15
    }
}
