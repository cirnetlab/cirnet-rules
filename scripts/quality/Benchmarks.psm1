#requires -Version 7.0
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot '../shared/Bundle.psm1')

$script:benchmarkVerdicts = @('FAIL', 'BLOCKED', 'NOT_RUN', 'PASS')
$script:digestPattern = '^[a-f0-9]{64}\z'
$script:revisionPattern = '^[a-f0-9]{40}\z'
$script:casePattern = '^(?:E[0-9]{2}|[a-z][a-z0-9]*(?:-[a-z0-9]+)+)\z'
$script:utf8 = [Text.UTF8Encoding]::new($false, $true)

function Read-BenchmarkArtifact([string]$Path, [string]$Sha256, [long]$ExpectedBytes = -1) {
    if ($Sha256 -notmatch $script:digestPattern) { throw 'Benchmark artifact requires a SHA-256 pin.' }
    $fullPath = Resolve-CirnetRoot ([IO.Path]::GetFullPath($Path, (Get-Location).ProviderPath))
    $file = [IO.FileInfo]::new($fullPath)
    if (!$file.Exists -or $file.Length -gt 16MB -or $file.LinkType -eq 'HardLink') {
        throw "Missing or unsafe benchmark artifact '$($file.Name)'."
    }
    $stream = $file.OpenRead()
    try {
        if ($stream.Length -gt 16MB) { throw "Oversized benchmark artifact '$($file.Name)'." }
        $bytes = [byte[]]::new($stream.Length)
        for ($offset = 0; $offset -lt $bytes.Length; $offset += $read) {
            $read = $stream.Read($bytes, $offset, $bytes.Length - $offset)
            if ($read -eq 0) { throw "Benchmark artifact '$($file.Name)' changed while reading." }
        }
        if ($stream.ReadByte() -ne -1) { throw "Benchmark artifact '$($file.Name)' changed while reading." }
    } finally {
        $stream.Dispose()
    }
    $observed = Get-CirnetPayloadHash $bytes
    if ($observed -ine $Sha256 -or ($ExpectedBytes -ge 0 -and $bytes.Length -ne $ExpectedBytes)) {
        throw "Benchmark artifact digest mismatch for '$($file.Name)'."
    }
    try { $record = ConvertFrom-Json -InputObject ($script:utf8.GetString($bytes)) -AsHashtable -NoEnumerate }
    catch { throw "Invalid JSON in benchmark artifact '$($file.Name)'." }
    [ordered]@{record = $record; reference = [ordered]@{path = $fullPath; sha256 = $observed; bytes = $bytes.Length}}
}

function Test-BenchmarkCount($Value) {
    ($Value -is [int] -or $Value -is [long]) -and $Value -ge 0
}

function Test-BenchmarkNumber($Value) {
    ($Value -is [int] -or $Value -is [long] -or $Value -is [double]) -and
        $Value -ge 0 -and ![double]::IsNaN($Value) -and ![double]::IsInfinity($Value)
}

function Get-BenchmarkCount($Value) {
    if (Test-BenchmarkCount $Value) { $Value }
}

function Test-BenchmarkDigestMap($Value) {
    if ($Value -isnot [System.Collections.IDictionary] -or !$Value.Count) { return $false }
    foreach ($digest in $Value.Values) {
        if ($digest -isnot [string] -or $digest -cnotmatch $script:digestPattern) { return $false }
    }
    return $true
}

function Read-BenchmarkIndexMember([string]$Root, $Index, [string]$Relative) {
    $entry = $Index[$Relative]
    if ($entry -isnot [System.Collections.IDictionary] -or !(Test-BenchmarkCount $entry['bytes'])) {
        throw 'Missing or malformed benchmark evidence index entry.'
    }
    Read-BenchmarkArtifact (Resolve-CirnetPath $Root $Relative) $entry['sha256'] $entry['bytes']
}

function Get-AgentRubric($Scenario, $Reviewed) {
    $criteria = [ordered]@{
        taskSuccess = $Scenario['rubric']
        architectureCompliance = $Scenario['architecture']
        verificationCoverage = $Scenario['verification']
        privacy = @('data and access boundaries')
    }
    $projection = [ordered]@{}
    foreach ($dimension in $criteria.Keys) {
        $recorded = if ($null -ne $Reviewed) { $Reviewed[$dimension] }
        $expected = @($criteria[$dimension])
        if ($Reviewed -and (!$recorded -or $recorded['status'] -cnotin $script:benchmarkVerdicts -or
            $recorded['checks'] -isnot [array] -or $recorded['checks'].Count -ne $expected.Count)) {
            throw 'Agent quality report rubric does not match the catalog.'
        }
        $checks = for ($i = 0; $i -lt $expected.Count; $i++) {
            $criterion = $expected[$i]
            $required = $dimension -cne 'verificationCoverage' -or $criterion -cnotin $Scenario['optionalVerification']
            if (!$recorded) {
                [ordered]@{criterion = $criterion; required = $required; status = 'NOT_RUN'; evidence = @()}
                continue
            }
            $review = $recorded['checks'][$i]
            if ($review['criterion'] -cne $criterion -or $review['required'] -isnot [bool] -or
                $review['required'] -ne $required -or $review['status'] -cnotin $script:benchmarkVerdicts -or
                $review['reason'] -isnot [string] -or [string]::IsNullOrWhiteSpace($review['reason']) -or
                $review['evidence'] -isnot [array] -or
                ($review['status'] -cin @('PASS', 'FAIL') -and !$review['evidence'].Count)) {
                throw 'Agent quality report criterion does not match the catalog.'
            }
            [ordered]@{criterion = $criterion; required = $required; status = $review['status']; reason = $review['reason']; evidence = $review['evidence']}
        }
        if ($recorded -and $recorded['status'] -ceq 'PASS' -and
            @($checks | Where-Object { ($_.required -and $_.status -cne 'PASS') -or $_.status -ceq 'FAIL' }).Count) {
            throw 'Agent quality dimension claims PASS without supporting criterion results.'
        }
        $projection[$dimension] = [ordered]@{status = if ($recorded) { $recorded['status'] } else { 'NOT_RUN' }; checks = @($checks)}
    }
    $projection
}

<#
.SYNOPSIS
Read a pinned Candidate preview or an executed, sealed benchmark session.
.DESCRIPTION
Consumes the existing manifest v3, compatibility summary v3, index v1 and optional
quality report v2. Role and rubric verdicts originate with the owner artifacts.
#>
function Get-CirnetAgentBenchmark {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory)][string]$SessionPath,
        [Parameter(Mandatory)][string]$ManifestSha256,
        [string]$SummarySha256,
        [string]$EvidenceIndexSha256,
        [string]$QualityReportSha256
    )
    $root = Resolve-CirnetRoot ([IO.Path]::GetFullPath($SessionPath, (Get-Location).ProviderPath))
    $manifestArtifact = Read-BenchmarkArtifact (Join-Path $root 'manifest.json') $ManifestSha256
    $manifest = $manifestArtifact.record
    if ($manifest -isnot [System.Collections.IDictionary] -or $manifest['schema'] -ne 3 -or
        $manifest['cohort'] -cne 'Candidate' -or $manifest['mode'] -cnotin @('PREVIEW', 'TEST_SHIM', 'NATIVE_COMPATIBILITY') -or
        $manifest['session'] -cnotmatch '^[A-Za-z0-9][A-Za-z0-9_-]{0,79}\z' -or $manifest['session'] -cne (Split-Path -Leaf $root) -or
        $manifest['sourceRevision'] -cnotmatch $script:revisionPattern -or $manifest['cases'] -isnot [array] -or
        !$manifest['cases'].Count -or $manifest['cases'].Count -gt 20 -or $manifest['maximumRoleCalls'] -ne $manifest['cases'].Count -or
        @($manifest['cases'] | Sort-Object -Unique -CaseSensitive).Count -ne $manifest['cases'].Count -or
        @($manifest['cases'].Where({ $_ -isnot [string] -or $_ -cnotmatch $script:casePattern })).Count) {
        throw 'Invalid Agent benchmark manifest.'
    }
    $catalog = Read-BenchmarkArtifact (Join-Path $root 'evaluator/cases.json') $manifest['evaluator']['cases.json']
    if ($catalog.record -isnot [array]) { throw 'Invalid Agent benchmark catalog.' }
    $preview = $manifest['mode'] -ceq 'PREVIEW'
    $summary = $index = $report = $null
    $references = [ordered]@{manifest = $manifestArtifact.reference; catalog = $catalog.reference}
    if ($preview) {
        if ($SummarySha256 -or $EvidenceIndexSha256 -or $QualityReportSha256) {
            throw 'An Agent benchmark preview has only a manifest and frozen inputs.'
        }
    } else {
        $summaryArtifact = Read-BenchmarkArtifact (Join-Path $root 'compatibility-summary.json') $SummarySha256
        $indexArtifact = Read-BenchmarkArtifact (Join-Path $root 'evidence-index.json') $EvidenceIndexSha256
        $summary = $summaryArtifact.record
        if ($summary['schema'] -ne 3 -or $summary['cohort'] -cne 'Candidate' -or $summary['mode'] -cne $manifest['mode'] -or
            $summary['modelRequested'] -cne $manifest['modelRequested'] -or $summary['effortRequested'] -cne $manifest['effortRequested'] -or
            $summary['maximumRoleCalls'] -ne $manifest['maximumRoleCalls'] -or $summary['cases'] -isnot [array] -or
            ($summary['cases'].id -join ',') -cne ($manifest['cases'] -join ',')) {
            throw 'Agent compatibility summary identity does not match the manifest.'
        }
        $index = $indexArtifact.record['files']
        if ($indexArtifact.record['schema'] -ne 1 -or $index -isnot [System.Collections.IDictionary]) {
            throw 'Invalid Agent benchmark evidence index.'
        }
        foreach ($artifact in @($manifestArtifact, $summaryArtifact)) {
            $reference = $artifact.reference
            $entry = $index[(Split-Path -Leaf $reference.path)]
            if (!$entry -or $entry['sha256'] -cne $reference.sha256 -or $entry['bytes'] -ne $reference.bytes) {
                throw 'Agent evidence index identity does not match the session.'
            }
        }
        $references.compatibilitySummary = $summaryArtifact.reference
        $references.evidenceIndex = $indexArtifact.reference
        if ($QualityReportSha256) {
            $reportArtifact = Read-BenchmarkArtifact (Join-Path $root 'quality-report.json') $QualityReportSha256
            $report = $reportArtifact.record
            if ($report['schema'] -ne 2 -or $report['source'] -cne $manifest['mode'] -or
                $report['sourceRevision'] -cne $manifest['sourceRevision'] -or
                $report['manifestSha256'] -cne $manifestArtifact.reference.sha256 -or
                $report['evidenceIndexSha256'] -cne $indexArtifact.reference.sha256 -or
                $report['reviewSha256'] -cnotmatch $script:digestPattern -or [string]::IsNullOrWhiteSpace($report['reviewer']) -or
                $report['status'] -cnotin $script:benchmarkVerdicts -or
                ($report['status'] -ceq 'PASS' -and $manifest['mode'] -cne 'NATIVE_COMPATIBILITY') -or
                $report['cases'] -isnot [array] -or ($report['cases'].id -join ',') -cne ($manifest['cases'] -join ',')) {
                throw 'Agent quality report identity does not match the sealed session.'
            }
            $references.qualityReport = $reportArtifact.reference
        }
    }
    $cases = @(for ($i = 0; $i -lt $manifest['cases'].Count; $i++) {
        $id = $manifest['cases'][$i]
        $scenarios = @($catalog.record.Where({ $_['id'] -ceq $id }))
        if ($scenarios.Count -ne 1) { throw 'Agent benchmark scenario is missing or duplicated in the frozen catalog.' }
        $result = if ($summary) { $summary['cases'][$i] }
        $reviewed = if ($report) { $report['cases'][$i] }
        $execution = if ($result) { $result['status'] } else { 'NOT_RUN' }
        if ($execution -cnotin @('FAIL', 'BLOCKED', 'NOT_RUN', 'TEST_SHIM_OBJECTIVE_PASS', 'OBJECTIVE_PASS_REVIEW_REQUIRED') -or
            ($execution -ceq 'TEST_SHIM_OBJECTIVE_PASS' -and $manifest['mode'] -cne 'TEST_SHIM') -or
            ($execution -ceq 'OBJECTIVE_PASS_REVIEW_REQUIRED' -and $manifest['mode'] -cne 'NATIVE_COMPATIBILITY') -or
            ($reviewed -and ($reviewed['execution'] -cne $execution -or $reviewed['status'] -cnotin $script:benchmarkVerdicts -or
                !$reviewed['quality'] -or ($reviewed['status'] -ceq 'PASS' -and $execution -cne 'OBJECTIVE_PASS_REVIEW_REQUIRED') -or
                ($execution -ceq 'FAIL' -and $reviewed['status'] -cne 'FAIL') -or
                ($execution -ceq 'BLOCKED' -and $reviewed['status'] -cnotin @('FAIL', 'BLOCKED'))))) {
            throw 'Agent report verdict conflicts with compatibility results.'
        }
        $direct = if ($result) { $result['direct'] }
        $run = $session = $inputTokens = $process = $objective = $null
        $roleReferences = [ordered]@{}
        if ($direct -and $direct['record']) {
            $prefix = "trials/$id/Direct"
            if ($direct['record'] -cne "$prefix/run.json") { throw 'Agent role evidence location does not match the scenario.' }
            $roleArtifact = Read-BenchmarkIndexMember $root $index "$prefix/run.json"
            $roleSession = Read-BenchmarkIndexMember $root $index "$prefix/session.json"
            $run = $roleArtifact.record
            $session = $roleSession.record
            if ($run['id'] -cne $id -or $run['role'] -cne 'Direct' -or $session['role'] -cne 'Direct' -or
                $run['cohort'] -cne 'Candidate' -or $session['cohort'] -cne 'Candidate' -or $session['mode'] -cne 'execute' -or
                $run['sourceRevision'] -cne $manifest['sourceRevision'] -or $session['sourceRevision'] -cne $manifest['sourceRevision'] -or
                $session['requestedModel'] -cne $manifest['modelRequested'] -or $session['requestedEffort'] -cne $manifest['effortRequested'] -or
                $session['casesSha256'] -cne $catalog.reference.sha256 -or
                $session['runnerSha256'] -cne $manifest['runner']['scripts/benchmark/role.ps1'] -or
                $session['evaluatorSha256'] -cne $manifest['evaluator']['checks.mjs'] -or
                $run['execution'] -cne $direct['execution'] -or $run['verdict'] -cne $direct['verdict'] -or
                [bool]$run['startUtc'] -ne $direct['invoked']) {
                throw 'Agent indexed role identity does not match the session.'
            }
            if ($direct['invoked']) {
                $expectedClient = if ($manifest['mode'] -ceq 'TEST_SHIM') { 'test-shim' } else { 'native-cli' }
                if ($run['client']['kind'] -cne $expectedClient) { throw 'Invoked Agent client differs from the session mode.' }
            }
            $process = $run['process']
            $trace = $run['trace']
            $usage = if ($trace) { $trace['normalizedUsage'] }
            $summaryUsage = $direct['usage']
            $inputTokens = if ($usage -and $usage['source'] -ceq 'ACTUAL') { Get-BenchmarkCount $usage['input'] }
            $duration = if ($process) { Get-BenchmarkCount $process['durationMilliseconds'] }
            $toolCalls = if ($trace -and $trace['uniqueTools'] -is [array]) { $trace['uniqueTools'].Count }
            $privacyHits = if ($trace) { Get-BenchmarkCount $trace['privacyHits'] }
            if ($duration -ne (Get-BenchmarkCount $direct['durationMilliseconds']) -or
                $toolCalls -ne (Get-BenchmarkCount $direct['toolCalls']) -or
                $privacyHits -ne (Get-BenchmarkCount $direct['privacyHits']) -or
                ($null -ne $inputTokens -and ($manifest['mode'] -cne 'NATIVE_COMPATIBILITY' -or
                    $manifest['inputMeasurement'] -cne 'INITIAL' -or $summaryUsage -isnot [System.Collections.IDictionary] -or
                    $summaryUsage['source'] -cne 'ACTUAL' -or $summaryUsage['input'] -ne $inputTokens)) -or
                ($null -eq $inputTokens -and $summaryUsage -is [System.Collections.IDictionary])) {
                throw 'Agent metrics conflict with indexed role evidence.'
            }
            $roleReferences.run = $roleArtifact.reference
            $roleReferences.session = $roleSession.reference
            if ($run['objective']) {
                $ownerObjective = $run['objective']
                $objective = [ordered]@{
                    status = $ownerObjective['status']
                    processExitCode = if ($run['objectiveProcess']) { $run['objectiveProcess']['exitCode'] }
                    checks = @($ownerObjective['checks'] | Where-Object { $null -ne $_ } | ForEach-Object {
                        [ordered]@{name = $_['name']; status = $_['status']}
                    })
                }
            }
            if ($execution -cin @('TEST_SHIM_OBJECTIVE_PASS', 'OBJECTIVE_PASS_REVIEW_REQUIRED') -and
                (!$direct['invoked'] -or $direct['execution'] -cne 'COMPLETED' -or !$process -or $process['exitCode'] -ne 0 -or
                !$objective -or $objective.status -cne 'PASS' -or $objective.processExitCode -ne 0)) {
                throw 'Agent objective verdict conflicts with indexed stage results.'
            }
        } elseif ($direct -and ($direct['invoked'] -or $execution -cin @('TEST_SHIM_OBJECTIVE_PASS', 'OBJECTIVE_PASS_REVIEW_REQUIRED'))) {
            throw 'An observed Agent role requires indexed role evidence.'
        } else {
            $trace = $duration = $toolCalls = $privacyHits = $null
        }
        $rubric = Get-AgentRubric $scenarios[0] $(if ($reviewed) { $reviewed['quality'] })
        if ($reviewed -and $reviewed['status'] -ceq 'PASS' -and
            (@($rubric.Values | Where-Object status -CNE 'PASS').Count -or $privacyHits)) {
            throw 'Agent case claims PASS without passing recorded rubric dimensions.'
        }
        [ordered]@{
            id = $id; language = $scenarios[0]['language']; execution = $execution
            roleExecution = if ($direct) { $direct['execution'] } else { 'NOT_RUN' }
            roleVerdict = if ($direct -and $direct['verdict']) { $direct['verdict'] } else { 'NOT_RUN' }
            status = if ($reviewed) { $reviewed['status'] } elseif ($execution -cin @('FAIL', 'BLOCKED')) { $execution } else { 'NOT_RUN' }
            invoked = [bool]($direct -and $direct['invoked'])
            quality = $rubric
            objective = $objective
            stages = @(if ($trace) { $trace['rtlStages'] | Where-Object { $null -ne $_ } | ForEach-Object {
                    [ordered]@{stage = $_['stage']; exitCode = $_['exitCode']; tool = $_['tool']; signal = $_['signal']; error = $_['error']}
            } })
            processExitCode = if ($process) { $process['exitCode'] }
            metrics = [ordered]@{
                durationMilliseconds = $duration; toolCalls = $toolCalls; privacyHits = $privacyHits
                inputTokens = $inputTokens; outputTokens = $null
            }
            environment = if ($session) {
                [ordered]@{
                    clientKind = $run['client']['kind']; clientVersion = $run['client']['version']
                    availableTools = @($session['toolchain'].Keys | Sort-Object)
                    serverModel = if ($direct['serverModel'] -cne 'NOT_AVAILABLE') { $direct['serverModel'] }
                    effectiveEffort = if ($direct['effectiveEffort'] -cne 'NOT_VERIFIED') { $direct['effectiveEffort'] }
                }
            }
            artifacts = $roleReferences
        }
    })
    $verdict = @($script:benchmarkVerdicts.Where({ $_ -cin $cases.status }))[0]
    if ($report -and $report['status'] -cne $verdict) { throw 'Agent quality report verdict conflicts with its case results.' }
    $observedCalls = @($cases.Where({ $_.invoked })).Count
    [ordered]@{
        domain = 'agent-benchmark'; status = $verdict; mode = $manifest['mode']; session = $manifest['session']
        sourceRevision = $manifest['sourceRevision']; sourceKind = $manifest['sourceKind']
        modelRequested = $manifest['modelRequested']; effortRequested = $manifest['effortRequested']
        plannedRoleCalls = $manifest['maximumRoleCalls']; observedRoleCalls = $observedCalls
        observedNativeCalls = if ($manifest['mode'] -ceq 'NATIVE_COMPATIBILITY') { $observedCalls } else { 0 }
        methodology = [ordered]@{
            timeoutSecondsPerRole = $manifest['timeoutSecondsPerRole']; inputMeasurement = $manifest['inputMeasurement']
            evaluatorSha256 = $manifest['evaluator']['checks.mjs']
            runnerSha256 = $manifest['runner']['scripts/benchmark/role.ps1']
            reporterSha256 = $manifest['runner']['scripts/benchmark/report.mjs']
            toolCallCounting = 'Unique tool IDs in the recorded trace.'
        }
        review = if ($report) {
            [ordered]@{status = 'RECORDED'; reviewer = $report['reviewer']; sha256 = $report['reviewSha256']}
        } else { [ordered]@{status = 'NOT_RUN'; reviewer = $null; sha256 = $null} }
        artifacts = $references; cases = @($cases)
    }
}

function Get-PaletteStatistics($Statistics, [long]$ExpectedSamples) {
    if ($Statistics -isnot [System.Collections.IDictionary] -or !(Test-BenchmarkCount $Statistics['samples']) -or
        $Statistics['samples'] -ne $ExpectedSamples) { throw 'Malformed software benchmark measurement.' }
    $projection = [ordered]@{samples = $Statistics['samples']}
    foreach ($name in @('p50Ms', 'p95Ms', 'maxMs', 'totalMs')) {
        if (!(Test-BenchmarkNumber $Statistics[$name])) { throw 'Malformed software benchmark measurement.' }
        $projection[$name] = $Statistics[$name]
    }
    if ($projection.p50Ms -gt $projection.p95Ms -or $projection.p95Ms -gt $projection.maxMs -or
        $projection.maxMs -gt $projection.totalMs) { throw 'Malformed software benchmark measurement ordering.' }
    $projection
}

function Get-PaletteSearch($Measurement, [long]$Samples, [long]$QueryCount) {
    [ordered]@{
        batch = Get-PaletteStatistics $Measurement['batch'] $Samples
        allQueries = Get-PaletteStatistics $Measurement['allQueries'] ($Samples * $QueryCount)
    }
}

<#
.SYNOPSIS
Read the pinned component palette owner benchmark report v1.
.DESCRIPTION
Projects measured search statistics in milliseconds and retains the raw owner
report as a reference. An owner speedup is exposed for a compatible same-process pair.
#>
function Get-CirnetSoftwareBenchmark {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory)][string]$ReportPath,
        [Parameter(Mandatory)][string]$ReportSha256
    )
    $artifact = Read-BenchmarkArtifact $ReportPath $ReportSha256
    $report = $artifact.record
    if ($report -isnot [System.Collections.IDictionary] -or $report['schemaVersion'] -ne 1 -or
        $report['sourceHashes'] -isnot [System.Collections.IDictionary] -or
        $report['environment'] -isnot [System.Collections.IDictionary] -or
        $report['config'] -isnot [System.Collections.IDictionary] -or
        $report['methodology'] -isnot [System.Collections.IDictionary] -or
        $report['baselineSearchOrigin'] -isnot [System.Collections.IDictionary] -or
        $report['querySet'] -isnot [array] -or !$report['querySet'].Count -or
        $report['search'] -isnot [array] -or !$report['search'].Count) { throw 'Invalid component palette benchmark report.' }
    $config = $report['config']
    $environment = $report['environment']
    $source = $report['sourceHashes']
    $baselineOrigin = $report['baselineSearchOrigin']
    $methodology = $report['methodology']
    $candidateRevision = if ($report['currentHead'] -cmatch $script:revisionPattern) { $report['currentHead'] }
    if ($report['baselineRef'] -cnotmatch $script:revisionPattern -or
        !(Test-BenchmarkDigestMap $source['baseline']) -or !(Test-BenchmarkDigestMap $source['current']) -or
        !(Test-BenchmarkDigestMap $report['sharedDependencyHashes']) -or $source['sharedComponentModel'] -cnotmatch $script:digestPattern -or
        $methodology['clock'] -cne 'performance.now milliseconds' -or !$methodology['quantiles'] -or !$methodology['queryBatch'] -or
        $config['baselineOnly'] -isnot [bool] -or !(Test-BenchmarkCount $config['warmups']) -or
        !(Test-BenchmarkCount $config['searchSamples']) -or !$config['searchSamples'] -or
        !(Test-BenchmarkCount $config['thumbnailSamples']) -or !$config['thumbnailSamples'] -or
        $baselineOrigin['mode'] -cnotin @('fresh same process', 'reused unchanged earlier process')) {
        throw 'Invalid component palette benchmark methodology or provenance.'
    }
    $knownEnvironment = !@(@('node', 'v8', 'esbuild', 'threeRevision', 'os', 'cpu').Where({
        [string]::IsNullOrWhiteSpace($environment[$_]) -or $environment[$_] -ceq 'unknown'
    })).Count
    $sameProcess = $baselineOrigin['mode'] -ceq 'fresh same process'
    if ($sameProcess -eq [bool]$config['reuseBaselineSearch'] -or
        (!$sameProcess -and $baselineOrigin['report'] -cne $config['reuseBaselineSearch'])) {
        throw 'Software benchmark comparison provenance conflicts with the owner configuration.'
    }
    $search = foreach ($record in $report['search']) {
        if (!(Test-BenchmarkCount $record['count']) -or !$record['count'] -or !$record['fixture'] -or !$record['baseline'] -or
            ([bool]$record['current'] -eq $config['baselineOnly'])) { throw 'Invalid component palette workload identity.' }
        $baseline = Get-PaletteSearch $record['baseline'] $config['searchSamples'] $report['querySet'].Count
        $candidate = if ($record['current']) { Get-PaletteSearch $record['current'] $config['searchSamples'] $report['querySet'].Count }
        $compatible = $candidate -and $candidateRevision -and $knownEnvironment -and $sameProcess
        $hasSpeedup = $compatible -and $candidate.batch.p50Ms -gt 0 -and (Test-BenchmarkNumber $record['batchMedianSpeedup'])
        [ordered]@{
            workload = $record['fixture']; itemCount = $record['count']; baseline = $baseline; candidate = $candidate
            indexConstruction = if ($record['indexConstruction']) { Get-PaletteStatistics $record['indexConstruction'] $config['searchSamples'] }
            comparison = [ordered]@{
                status = if ($hasSpeedup) { 'COMPATIBLE' } else { 'UNAVAILABLE' }
                batchMedianSpeedup = if ($hasSpeedup) { $record['batchMedianSpeedup'] }
                reason = if ($hasSpeedup) { 'Owner calculated the comparison from the same workload and process.' } else { 'A compatible same-process pair and reported ratio are required.' }
            }
        }
    }
    [ordered]@{
        domain = 'software-benchmark'; status = 'NOT_RUN'; measurementStatus = 'MEASURED'
        workload = 'cirnet-interface/component-palette-search'; unit = 'ms'; warmups = $config['warmups']
        capturedAtUtc = $report['capturedAtUtc']; finishedAtUtc = $report['finishedAtUtc']
        repetitions = [ordered]@{search = $config['searchSamples']; thumbnails = $config['thumbnailSamples']}
        methodology = $methodology; environment = $environment; querySet = $report['querySet']
        provenance = [ordered]@{
            baseline = [ordered]@{revision = $report['baselineRef']; source = $report['historicalSourceOrigin']; sourceHashes = $source['baseline']; measurementOrigin = $baselineOrigin['mode']}
            candidate = [ordered]@{revision = $candidateRevision; sourceHashes = $source['current']; worktreeStatus = $report['workingTreeAtStart']}
            sharedComponentModelSha256 = $source['sharedComponentModel']; sharedDependencyHashes = $report['sharedDependencyHashes']
            baselineEnvironment = if ($sameProcess) { $environment } else { $baselineOrigin['environment'] }
        }
        artifacts = [ordered]@{ownerReport = $artifact.reference}
        search = @($search)
        limitations = @('The owner harness supplies measurements without a quality threshold.',
            'The owner report contains additional thumbnail CPU-boundary statistics. Browser, GPU, CPU utilization, and memory consumption measurements are unavailable.')
    }
}

Export-ModuleMember -Function Get-CirnetAgentBenchmark, Get-CirnetSoftwareBenchmark
