#requires -Version 7.2
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot '../shared/Bundle.psm1')
Import-Module (Join-Path $PSScriptRoot '../shared/ControlledProcess.psm1')
Import-Module (Join-Path $PSScriptRoot '../continuity/Checkpoint.psm1')
Import-Module (Join-Path $PSScriptRoot '../continuity/Repository.psm1')

function Read-CirnetQualityArtifact([string]$Path, [string]$Sha256) {
    if ($Sha256 -cnotmatch '^[a-f0-9]{64}\z') { throw 'Supply the externally pinned artifact SHA-256.' }
    $resolved = Resolve-CirnetRoot -Path $Path
    $file = Get-Item -LiteralPath $resolved -Force -ErrorAction SilentlyContinue
    if ($file -isnot [IO.FileInfo] -or $file.LinkType -or
        ($file.Attributes -band ([IO.FileAttributes]::ReparsePoint -bor [IO.FileAttributes]::Device))) {
        throw 'Quality artifact is unavailable or is not a regular file.'
    }
    if (!$IsWindows) {
        $stat = $file.PSObject.Properties['UnixStat']
        if (!$stat -or !$stat.Value -or [string]$stat.Value.ItemType -cne 'File' -or $stat.Value.HardlinkCount -ne 1) {
            throw 'Quality artifact has an unsupported filesystem type.'
        }
    }
    $content = Read-ContinuityBytes $resolved 8MB
    if ((Get-CirnetPayloadHash $content) -cne $Sha256) { throw 'Quality artifact SHA-256 mismatch.' }
    ,$content
}

function Invoke-CirnetQualityTool {
    param([string]$Executable,[string]$WorkingDirectory,[string[]]$Arguments,[int[]]$ExitCodes=@(0),[int]$Seconds=35)
    $info = [Diagnostics.ProcessStartInfo]::new($Executable)
    $info.WorkingDirectory = $WorkingDirectory
    $info.UseShellExecute = $false
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    foreach ($name in @($info.Environment.Keys)) {
        if ($name -match '^(GIT_|NODE_|CODEX_|CLAUDE_|ANTHROPIC_|OPENAI_|GH_|GITHUB_)') {
            [void]$info.Environment.Remove($name)
        }
    }
    foreach ($argument in $Arguments) { $info.ArgumentList.Add($argument) }
    $result = Invoke-CirnetControlledProcess -Info $info -TimeoutSeconds $Seconds -StdoutLimit 4MB -StderrLimit 16KB
    if ($result.State -cne 'Finished') { throw "Quality tool process stopped ($($result.State))." }
    if ($result.StdoutOverflow -or $result.StderrOverflow) { throw 'Quality tool process output exceeded its limit.' }
    if ($result.ExitCode -cnotin $ExitCodes) { throw "Quality tool invocation failed (exit $($result.ExitCode))." }
    $result
}

function Get-CirnetQualityJson {
    param([string]$Executable,[string]$WorkingDirectory,[string[]]$Arguments,[int[]]$ExitCodes=@(0))
    $output = Invoke-CirnetQualityTool $Executable $WorkingDirectory $Arguments $ExitCodes
    ConvertFrom-ContinuityJson $output.Stdout -UniqueProperties
}

function Test-CirnetQualityBasis($Basis) {
    if ($Basis -isnot [Collections.IDictionary] -or $Basis.checkId -isnot [string] -or
        $Basis.checkId -cnotmatch '^[a-z0-9][a-z0-9-]{0,63}$' -or $Basis.criterionIds -isnot [array] -or
        !$Basis.criterionIds.Count -or $Basis.criterionIds.Count -gt 64 -or
        $Basis.inputs -isnot [Collections.IDictionary] -or !$Basis.inputs.Count -or $Basis.inputs.Count -gt 256) {
        return $false
    }
    $criteria=[Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    foreach($id in $Basis.criterionIds) {
        if ($id -isnot [string] -or $id -cnotmatch '^AC-[0-9]{2,4}$' -or !$criteria.Add($id)) { return $false }
    }
    foreach($key in 'commandSha256','toolSha256','environmentSha256','configurationSha256') {
        if($Basis[$key] -isnot [string] -or $Basis[$key] -cnotmatch '^[a-f0-9]{64}$') { return $false }
    }
    foreach($key in $Basis.inputs.psbase.Keys) {
        if ($key -isnot [string] -or !$key -or $key -match '(?:^/|\\|:|(?:^|/)\.\.?(?:/|$))' -or
            $Basis.inputs[$key] -isnot [string] -or $Basis.inputs[$key] -cnotmatch '^[a-f0-9]{64}$') { return $false }
    }
    $true
}

function Compare-CirnetQualityBasis($Expected, $Recorded) {
    if (!$Recorded) { return @{applicability='unavailable';reason='No bound observation exists.'} }
    if (!(Test-CirnetQualityBasis $Expected) -or !(Test-CirnetQualityBasis $Recorded)) {
        return @{applicability='incomplete';reason='The expected or recorded basis is incomplete or malformed.'}
    }
    if ($Expected.checkId -cne $Recorded.checkId -or
        (Get-ContinuityValueHash @($Expected.criterionIds)) -cne (Get-ContinuityValueHash @($Recorded.criterionIds))) {
        return @{applicability='incompatible';reason='Check identity or exact criterion coverage changed.'}
    }
    foreach ($key in 'commandSha256','toolSha256','environmentSha256') {
        if ($Expected[$key] -cne $Recorded[$key]) {
            return @{applicability='incompatible';reason="Command, toolchain or environment mismatch ($key)."}
        }
    }
    if ($Expected.configurationSha256 -cne $Recorded.configurationSha256 -or
        (Get-ContinuityValueHash $Expected.inputs) -cne (Get-ContinuityValueHash $Recorded.inputs)) {
        return @{applicability='stale';reason='Relevant source, dependency or configuration bytes changed.'}
    }
    if ($Expected.Contains('artifactSha256')) {
        if (!$Recorded.Contains('artifactSha256')) { return @{applicability='incomplete';reason='The required artifact identity was not recorded.'} }
        if ($Expected.artifactSha256 -cnotmatch '^[a-f0-9]{64}$' -or $Recorded.artifactSha256 -cnotmatch '^[a-f0-9]{64}$') {
            return @{applicability='incomplete';reason='Malformed artifact identity.'}
        }
        if ($Expected.artifactSha256 -cne $Recorded.artifactSha256) {
            return @{applicability='stale';reason='The expected artifact identity changed.'}
        }
    }
    @{applicability='applicable';reason='The measured command, criteria and relevant inputs are equivalent.'}
}

function Get-CirnetQualityObservedCheck($Basis, $Checkpoint, [string]$ExpectedExecutable, [string[]]$ExpectedArguments) {
    $row = [ordered]@{
        id=$Basis.checkId; criterionIds=@($Basis.criterionIds); originalVerdict='NOT_RUN'
        applicability='unavailable'; provenance='none'; reviewStatus='NOT_RUN'
        reason='No machine observation was recorded.'; checkpointId=$null; sourceRevision=$null
        currentBasis=$Basis; evidence=$null
    }
    if (!$Checkpoint) { return $row }
    $row.checkpointId = $Checkpoint.CheckpointId
    $checks = @($Checkpoint.Checks | Where-Object Id -CEQ $Basis.checkId)
    if (!$checks.Count) { return $row }
    if ($checks.Count -ne 1) { throw 'Checkpoint has duplicate quality observations.' }
    $check = $checks[0]
    $m = $check.Evidence
    $row.originalVerdict = $check.RecordedStatus
    if ((Get-ContinuityGitFingerprint $Checkpoint.Git.Recorded) -ceq $m.gitFingerprint) {
        $row.sourceRevision = [string]$Checkpoint.Git.Recorded.head
    }
    $row.evidence = [ordered]@{
        checkId=$check.Id; phase=$check.Phase; exitCode=$check.ExitCode
        toolSha256=$m.toolSha256; sourceFingerprint=$m.gitFingerprint
        referenceFingerprint=$m.referenceFingerprint
    }
    if ($check.Kind -cne 'test' -or $check.EvidenceOrigin -cne 'machine-observation' -or $check.Phase -cne 'finished' -or
        $m.cause -or $check.RecordedStatus -cnotin @('PASS','FAIL') -or ($m.exitCode -isnot [int] -and $m.exitCode -isnot [long]) -or
        ($m.exitCode -eq 0) -ne ($check.RecordedStatus -ceq 'PASS') -or $m.gitFingerprint -cne $m.afterGitFingerprint) {
        $row.applicability='incomplete'
        $row.reason='The existing observation has no stable controlled completion.'
        return $row
    }
    if ($Checkpoint.ReferenceProblems.Count -or
        (Get-ContinuityValueHash $Checkpoint.References) -cne $m.referenceFingerprint -or
        (Get-ContinuityValueHash $Basis.inputs) -cne (Get-ContinuityValueHash $m.inputs)) {
        $row.applicability='stale'
        $row.reason='A pinned reference or an observed check input changed.'
        return $row
    }
    if ($m.executable -cne $ExpectedExecutable -or $m.toolPath -cne $ExpectedExecutable -or
        ($m.arguments -join [char]0) -cne ($ExpectedArguments -join [char]0) -or $m.toolSha256 -cne $Basis.toolSha256) {
        $row.applicability='incompatible'
        $row.reason='The observed executable or arguments differ from the scoped check.'
        return $row
    }
    $expectedEnvironment = Get-ContinuityValueHash @{value=(Get-ContinuityValueHash $Basis)}
    if (!$m.Contains('environment') -or !$m.environment.Contains('CIRNET_QUALITY_BASIS')) {
        $row.applicability='incomplete'
        $row.reason='The existing result lacks an observed quality basis.'
        return $row
    }
    if ($m.environment.CIRNET_QUALITY_BASIS -cne $expectedEnvironment) {
        $row.applicability='incompatible'
        $row.reason='The observed criteria, toolchain or environment basis changed.'
        return $row
    }
    $row.applicability='applicable'
    $row.provenance='machine-observation'
    $row.reason='The sealed observation covers the exact command, criteria and equivalent inputs.'
    $row
}

function Get-CirnetQualityClaimObservation($Plan, $Obligation, $Claim, $Checkpoint,
        [string]$EvidenceId, [string]$CheckpointId, [string]$ResultPath, [string]$ResultSha256) {
    $row = [ordered]@{
        id=$Obligation.id; criterionIds=@($Obligation.criterionIds); originalVerdict='NOT_RUN'
        applicability='unavailable'; provenance='none'; reviewStatus='NOT_RUN'
        reason='No current verified claim is linked to this requirement.'; checkpointId=$CheckpointId
        sourceRevision=$null; evidence=@{path=$ResultPath;sha256=$ResultSha256;evidenceId=$EvidenceId}
    }
    if (!$Claim -or $Claim.reportStatus -cne 'VALIDATED' -or $Claim.checkpointId -cne $CheckpointId -or
        $Claim.evidenceId -cne $EvidenceId -or $Claim.outputOrigin -cne 'captured-stdout') { return $row }
    $row.originalVerdict = $Claim.claim.status
    if ($Claim.claim.mode -cne 'strict' -or $Claim.claim.revision -cne $Plan.candidate -or
        ($row.originalVerdict -ceq 'PASS' -and !$Claim.claim.executionVerified)) {
        $row.applicability='incomplete'
        $row.provenance='record-consistent'
        $row.reason='The captured claim has no strict stage observation for this candidate.'
        return $row
    }
    if (!$Checkpoint -or $Checkpoint.IntegrityStatus -cne 'PASS' -or $Checkpoint.CheckpointId -cne $CheckpointId -or
        !$Checkpoint.Git.Matches -or $Checkpoint.ReferenceProblems.Count -or
        $Checkpoint.Git.Current.head -cne $Plan.candidate -or
        (!$Plan.includeWorktree -and ($Checkpoint.Git.Current.staged.Count -or $Checkpoint.Git.Current.unstaged.Count -or
            $Checkpoint.Git.Current.untracked.Count))) {
        $row.applicability='stale'
        $row.reason='The verified claim does not describe the selected current candidate.'
        return $row
    }
    $hasCoverage = [Collections.Generic.List[object]]::new()
    foreach ($criterion in @($Obligation.criterionIds)) {
        $coverage = @($Checkpoint.Acceptance | Where-Object {
            $_.Id -ceq $criterion.ToLowerInvariant() -and $_.Checks -ccontains $EvidenceId
        })
        if ($coverage.Count -ne 1) {
            $row.applicability='incompatible'
            $row.reason='The checkpoint does not map the verified check to every required criterion.'
            return $row
        }
        $hasCoverage.Add($coverage[0])
    }
    if (!$hasCoverage.Count -or !@($Claim.claim.stages | Where-Object required).Count -or
        $Claim.claim.status -cnotin @('PASS','FAIL','NOT_RUN','BLOCKED')) {
        $row.applicability='incomplete'
        $row.reason='The claim lacks required stage coverage or a supported verdict.'
        return $row
    }
    $row.sourceRevision=$Plan.candidate
    $row.applicability='applicable'
    $row.provenance='machine-observation'
    $row.reviewStatus=if (@($hasCoverage | Where-Object ReviewStatus -CNE 'PASS').Count) {'NOT_RUN'} else {'PASS'}
    $row.reason='The current strict claim and sealed checkpoint cover the exact selected criterion mapping.'
    $row.evidence.stages=$Claim.claim.stages
    $row
}

Export-ModuleMember -Function Read-CirnetQualityArtifact, Invoke-CirnetQualityTool, Get-CirnetQualityJson,
    Compare-CirnetQualityBasis, Get-CirnetQualityObservedCheck, Get-CirnetQualityClaimObservation
