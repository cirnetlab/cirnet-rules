#requires -Version 7.2
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$rules = (Get-Item -LiteralPath (Join-Path $PSScriptRoot '../..')).FullName
Import-Module (Join-Path $rules 'scripts/quality/Evidence.psm1')
$expected = @{
    checkId='fixture-unit'; criterionIds=@('AC-04'); inputs=@{'src/calc.mjs'=('1'*64)}
    commandSha256=('2'*64); toolSha256=('3'*64); environmentSha256=('4'*64)
    configurationSha256=('5'*64); artifactSha256=('6'*64); sourceRevision=('1'*40)
}
$cases = @(
    @{key='sourceRevision';value=('2'*40);expect='applicable'}
    @{key='inputs';value=@{'src/calc.mjs'=('a'*64)};expect='stale'}
    @{key='configurationSha256';value=('a'*64);expect='stale'}
    @{key='artifactSha256';value=('a'*64);expect='stale'}
    @{key='artifactSha256';value='bad';expect='incomplete'}
    @{key='criterionIds';value=@('AC-01');expect='incompatible'}
    @{key='commandSha256';value=('a'*64);expect='incompatible'}
    @{key='toolSha256';value=('a'*64);expect='incompatible'}
    @{key='environmentSha256';value=('a'*64);expect='incompatible'}
)
foreach ($case in $cases) {
    $observed = $expected.Clone()
    $observed[$case.key] = $case.value
    $answer = Compare-CirnetQualityBasis $expected $observed
    if ($answer.applicability -cne $case.expect) {
        throw "Incorrect quality applicability for $($case.key): $($answer.applicability)."
    }
}
$missing=$expected.Clone()
$missing.Remove('toolSha256')
if ((Compare-CirnetQualityBasis $expected $missing).applicability -cne 'incomplete' -or
    (Compare-CirnetQualityBasis $expected $null).applicability -cne 'unavailable') {
    throw 'An incomplete or unavailable observation was treated as applicable.'
}
Write-Output 'PASS eleven evidence applicability cases'

$invalid = $expected.Clone()
$invalid.inputs = @{}
if ((Compare-CirnetQualityBasis $invalid $invalid).applicability -cne 'incomplete') {
    throw 'Two malformed bases must not be reusable.'
}
$plan = @{candidate=('1'*40);includeWorktree=$false}
$obligation = @{id='native-test';criterionIds=@('AC-04')}
$claim = @{reportStatus='VALIDATED';checkpointId=('a'*32);evidenceId='strict-claim';outputOrigin='captured-stdout'
    claim=@{executionVerified=$true;status='PASS';mode='strict';revision=$plan.candidate;stages=@(@{id='assertions';required=$true;status='PASS'})}}
$saved = @{IntegrityStatus='PASS';CheckpointId=('a'*32);ReferenceProblems=@()
    Git=@{Matches=$true;Current=@{head=$plan.candidate;staged=@();unstaged=@();untracked=@()}}
    Acceptance=@(@{Id='ac-04';Checks=@('strict-claim');ReviewStatus='NOT_RUN'})}
function Read-ClaimProjection { Get-CirnetQualityClaimObservation $plan $obligation $claim $saved 'strict-claim' ('a'*32) 'results.json' ('b'*64) }
$linked = Read-ClaimProjection
if ($linked.applicability -cne 'applicable' -or $linked.reviewStatus -cne 'NOT_RUN') { throw 'Verified claim mapping or review status was lost.' }
$claim.claim.executionVerified=$false
$claim.claim.status='FAIL'
$claim.claim.stages[0].status='FAIL'
$failure=Read-ClaimProjection
if ($failure.originalVerdict -cne 'FAIL' -or $failure.applicability -cne 'applicable') {
    throw 'A validated strict failure was lost.'
}
$obligation.criterionIds = @('AC-99')
if ((Read-ClaimProjection).applicability -cne 'incompatible') { throw 'A claim was reused for an unrelated criterion.' }
$obligation.criterionIds = @('AC-04')
$saved.Git.Current.head = '3'*40
if ((Read-ClaimProjection).applicability -cne 'stale') { throw 'A mismatched candidate was treated as current.' }
Write-Output 'PASS strict claim mapping, basis shape and provenance checks'

$artifact = Join-Path (Get-Item -LiteralPath ([IO.Path]::GetTempPath())).FullName ('cirnet-quality-artifact-' + [guid]::NewGuid().ToString('N'))
$payload = [Text.Encoding]::UTF8.GetBytes('{"schemaVersion":1}')
try {
    [void][IO.Directory]::CreateDirectory($artifact)
    $file = Join-Path $artifact 'report.json'
    [IO.File]::WriteAllBytes($file, $payload)
    $digest = (Get-FileHash -LiteralPath $file).Hash.ToLowerInvariant()
    if ([Convert]::ToBase64String((Read-CirnetQualityArtifact $file $digest)) -cne [Convert]::ToBase64String($payload)) {
        throw 'Reading the pinned regular file changed its bytes.'
    }
    foreach ($case in @(
        @{Path=$file; Digest=('a'*64); Reason='SHA-256 mismatch'},
        @{Path=$artifact; Digest=$digest; Reason='not a regular file'}
    )) {
        try {
            $null = Read-CirnetQualityArtifact $case.Path $case.Digest
            throw 'Unsafe quality artifact was accepted.'
        }
        catch {
            if ($_.Exception.Message -cnotlike "*$($case.Reason)*") { throw }
        }
    }
    if (!$IsWindows) {
        $alias = Join-Path $artifact 'alias.json'
        try {
            $null = New-Item -ItemType HardLink -Path $alias -Target $file
            try {
                $null = Read-CirnetQualityArtifact $alias $digest
                throw 'A Unix hardlink was accepted as a quality artifact.'
            }
            catch {
                if ($_.Exception.Message -cnotlike '*not a regular file*' -and
                    $_.Exception.Message -cnotlike '*unsupported filesystem type*') { throw }
            }
        }
        finally { [IO.File]::Delete($alias) }
    }
    Write-Output 'PASS pinned regular artifact, mismatched digest and directory rejection'
}
finally {
    [IO.File]::Delete((Join-Path $artifact 'report.json'))
    [IO.Directory]::Delete($artifact)
}
