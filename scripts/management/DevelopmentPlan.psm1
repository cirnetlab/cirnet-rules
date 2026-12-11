#requires -Version 7.0
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot '../continuity/Repository.psm1')

$ledgerPath = 'management/development-plans.json'
$utf8 = [Text.UTF8Encoding]::new($false, $true)
$recordFields = @('id', 'kind', 'title', 'parentId', 'scope', 'repository', 'revision', 'paths', 'status',
    'priority', 'order', 'description', 'dependencies', 'requirements', 'acceptanceCriteria',
    'specification', 'specificationPath', 'references', 'checkpointKey')
$progressFields = @('id', 'summary', 'status', 'changes', 'decisions', 'blockers', 'checkpointKey', 'repositoryRevision', 'evidence')

function Stop-PlanOperation([string]$Message, [string]$Status = 'FAIL') {
    $failure = [InvalidOperationException]::new($Message)
    $failure.Data['PlanStatus'] = $Status
    throw $failure
}

function Assert-PlanFields($Value, [string[]]$Allowed, [string]$Label) {
    if ($Value -isnot [Collections.IDictionary]) { Stop-PlanOperation "$Label must be a JSON object." }
    foreach ($field in $Value.psbase.Keys) {
        if ($field -cnotin $Allowed) { Stop-PlanOperation "$Label contains an unsupported field." }
    }
}

function ConvertFrom-PlanElement([Text.Json.JsonElement]$Element) {
    switch ($Element.ValueKind) {
        'Object' {
            $items = [Collections.Specialized.OrderedDictionary]::new([StringComparer]::Ordinal)
            foreach ($property in $Element.EnumerateObject()) {
                if ($items.Contains($property.Name)) { Stop-PlanOperation 'JSON contains a duplicate field.' }
                $items.Add($property.Name, (ConvertFrom-PlanElement $property.Value))
            }
            return $items
        }
        'Array'   { return ,@(foreach ($value in $Element.EnumerateArray()) { ConvertFrom-PlanElement $value }) }
        'String'  { return $Element.GetString() }
        'Number'  {
            $integer = 0
            if ($Element.TryGetInt32([ref]$integer)) { return $integer }
            Stop-PlanOperation 'Numeric fields must be 32-bit integers.'
        }
        'True'    { return $true }
        'False'   { return $false }
        'Null'    { return $null }
        default   { Stop-PlanOperation 'Unsupported JSON value.' }
    }
}

function ConvertFrom-PlanJson([string]$Text) {
    $options = [Text.Json.JsonDocumentOptions]::new()
    $options.MaxDepth = 16
    try { $document = [Text.Json.JsonDocument]::Parse($Text.TrimStart([char]0xfeff), $options) }
    catch { Stop-PlanOperation 'Expected valid, bounded JSON.' }
    try { ConvertFrom-PlanElement $document.RootElement }
    finally { $document.Dispose() }
}

function Read-PlanText([IO.Stream]$Stream, [int]$Limit) {
    $buffer = [byte[]]::new(8192)
    $contents = [IO.MemoryStream]::new()
    try {
        while (($count = $Stream.Read($buffer, 0, $buffer.Length)) -gt 0) {
            if ($contents.Length + $count -gt $Limit) { Stop-PlanOperation 'JSON exceeds the size limit.' }
            $contents.Write($buffer, 0, $count)
        }
        try { $utf8.GetString($contents.GetBuffer(), 0, [int]$contents.Length) }
        catch { Stop-PlanOperation 'Expected valid UTF-8.' }
    }
    finally { $contents.Dispose() }
}

function Get-PlanString($Value, [string]$Label, [int]$Maximum, [switch]$Required) {
    if ($null -eq $Value -and -not $Required) { return '' }
    if ($Value -isnot [string] -or $Value.Length -gt $Maximum -or $Value -match '[\x00-\x08\x0b\x0c\x0e-\x1f]' -or
        ($Required -and [string]::IsNullOrWhiteSpace($Value))) {
        Stop-PlanOperation "$Label requires valid text of at most $Maximum characters."
    }
    $Value
}

function Get-PlanId($Value, [string]$Label) {
    $id = Get-PlanString $Value $Label 80 -Required
    if ($id -cnotmatch '^[a-z0-9][a-z0-9_-]{0,79}\z') {
        Stop-PlanOperation "$Label must use lowercase letters, digits, hyphens or underscores."
    }
    $id
}

function Get-PlanChoice($Value, [string]$Label, [string[]]$Choices, [string]$Default = '') {
    if ($null -eq $Value -and $Default) { return $Default }
    if ($Value -isnot [string] -or $Value -cnotin $Choices) {
        Stop-PlanOperation "$Label must be one of $($Choices -join ', ')."
    }
    $Value
}

function Get-PlanArray($Value, [string]$Label, [int]$Maximum = 64) {
    if ($null -eq $Value) { return ,@() }
    if ($Value -isnot [array] -or $Value.Count -gt $Maximum) {
        Stop-PlanOperation "$Label must be a JSON array with at most $Maximum entries."
    }
    return ,$Value
}

function Get-PlanPath($Value, [string]$Label, [switch]$AllowRoot) {
    $path = Get-PlanString $Value $Label 1024 -Required
    if ($AllowRoot -and $path -ceq '.') { return $path }
    foreach ($component in $path.Split('/')) {
        if ($component -in @('', '.', '..', '.git') -or $component -match '[\\:*?"<>|\x00-\x1f]|[ .]\z|^(?i:CON|PRN|AUX|NUL|COM[1-9¹²³]|LPT[1-9¹²³])(?:\.|$)') {
            Stop-PlanOperation "$Label requires a repository-relative path using forward slashes."
        }
    }
    $path
}

function Get-PlanRevision($Value, [string]$Label) {
    $revision = Get-PlanString $Value $Label 64
    if ($revision -and $revision -notmatch '^(?:[a-f0-9]{40}|[a-f0-9]{64})\z') {
        Stop-PlanOperation "$Label requires a full Git commit hash."
    }
    $revision.ToLowerInvariant()
}

function Get-PlanCheckpoint($Value) {
    $key = Get-PlanString $Value 'checkpointKey' 192
    if ($key -and $key -cnotmatch '^[A-Za-z0-9][A-Za-z0-9_.:-]*\z') {
        Stop-PlanOperation 'checkpointKey contains unsupported characters.'
    }
    $key
}

function Assert-UniqueValues([array]$Values, [string]$Label) {
    $seen = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    foreach ($value in $Values) {
        if (-not $seen.Add($value)) { Stop-PlanOperation "$Label contains a duplicate value." }
    }
}

function ConvertTo-PlanRecord($Value) {
    Assert-PlanFields $Value $recordFields 'record'
    $id = Get-PlanId $Value['id'] 'record.id'
    $kind = Get-PlanChoice $Value['kind'] 'kind' @('roadmap', 'milestone', 'plan')
    $title = Get-PlanString $Value['title'] 'title' 240 -Required
    $parentId = if ($null -ne $Value['parentId']) { Get-PlanId $Value['parentId'] 'parentId' }
    if ($kind -ceq 'roadmap' -and $null -ne $parentId) { Stop-PlanOperation 'A roadmap cannot have a parent.' }

    $repository = Get-PlanString $Value['repository'] 'repository' 192
    if ($repository -and $repository -notmatch '^[a-z0-9](?:[a-z0-9_.-]*[a-z0-9])?(?:/[a-z0-9](?:[a-z0-9_.-]*[a-z0-9])?)?\z') {
        Stop-PlanOperation 'repository requires a repository name or owner/name.'
    }
    $defaultScope = if ($repository) { 'repository' } else { 'organization' }
    $scope = Get-PlanChoice $Value['scope'] 'scope' @('organization', 'repository') $defaultScope
    $revision = Get-PlanRevision $Value['revision'] 'revision'
    $paths = @(foreach ($path in (Get-PlanArray $Value['paths'] 'paths')) { Get-PlanPath $path 'paths' -AllowRoot })
    $status = Get-PlanChoice $Value['status'] 'status' @('draft', 'approved') 'draft'
    if ($scope -ceq 'organization' -and ($repository -or $revision -or $paths.Count)) {
        Stop-PlanOperation 'Organization scope cannot specify a repository, revision or paths.'
    }
    if ($scope -ceq 'repository' -and -not $repository -and ($status -ceq 'approved' -or $revision -or $paths.Count)) {
        Stop-PlanOperation 'Repository scope requires a repository name.'
    }

    $order = 0
    if ($Value.Contains('order')) {
        $order = $Value['order']
        if ($order -isnot [int] -or $order -lt 0) { Stop-PlanOperation 'order requires a nonnegative integer.' }
    }
    $dependencies = @(foreach ($dependency in (Get-PlanArray $Value['dependencies'] 'dependencies')) {
        Get-PlanId $dependency 'dependencies'
    })
    $requirements = @(foreach ($requirement in (Get-PlanArray $Value['requirements'] 'requirements')) {
        Assert-PlanFields $requirement @('id', 'text') 'requirement'
        [ordered]@{
            id = Get-PlanId $requirement['id'] 'requirement.id'
            text = Get-PlanString $requirement['text'] 'requirement.text' 4000 -Required
        }
    })
    $requirementIds = @($requirements | ForEach-Object { $_['id'] })
    Assert-UniqueValues $requirementIds 'requirements'
    $criteria = @(foreach ($criterion in (Get-PlanArray $Value['acceptanceCriteria'] 'acceptanceCriteria')) {
        Assert-PlanFields $criterion @('id', 'text', 'requirementIds') 'acceptance criterion'
        $links = @(foreach ($link in (Get-PlanArray $criterion['requirementIds'] 'requirementIds')) {
            $requiredId = Get-PlanId $link 'requirementIds'
            if ($requiredId -cnotin $requirementIds) { Stop-PlanOperation 'An acceptance criterion links to an unknown requirement.' }
            $requiredId
        })
        Assert-UniqueValues $links 'requirementIds'
        [ordered]@{
            id = Get-PlanId $criterion['id'] 'criterion.id'
            text = Get-PlanString $criterion['text'] 'criterion.text' 4000 -Required
            requirementIds = $links
        }
    })
    if ($kind -ceq 'plan' -and $status -ceq 'approved' -and
        ($scope -cne 'repository' -or -not $revision -or -not $paths.Count -or -not $criteria.Count)) {
        Stop-PlanOperation 'Plan approval requires repository scope, a full revision, implementation paths and acceptance criteria.'
    }
    $references = @(foreach ($path in (Get-PlanArray $Value['references'] 'references')) { Get-PlanPath $path 'references' })
    $specification = Get-PlanString $Value['specification'] 'specification' 12000
    $specificationPath = Get-PlanString $Value['specificationPath'] 'specificationPath' 1024
    if ($specificationPath) { $specificationPath = Get-PlanPath $specificationPath 'specificationPath' }
    elseif ($specification -match '^[A-Za-z0-9_.-]+(?:/[A-Za-z0-9_.-]+)*\.(?:md|txt|rst|json)\z') {
        # Earlier callers can use a simple documentation path in the specification field.
        $specificationPath = Get-PlanPath $specification 'specification'
    }
    Assert-UniqueValues $paths 'paths'
    Assert-UniqueValues $references 'references'
    Assert-UniqueValues $dependencies 'dependencies'
    Assert-UniqueValues @($criteria | ForEach-Object { $_['id'] }) 'acceptanceCriteria'

    [ordered]@{
        id = $id
        kind = $kind
        title = $title
        parentId = $parentId
        scope = $scope
        repository = $repository
        revision = $revision
        paths = $paths
        status = $status
        priority = Get-PlanString $Value['priority'] 'priority' 80
        order = $order
        description = Get-PlanString $Value['description'] 'description' 8000
        dependencies = $dependencies
        requirements = $requirements
        acceptanceCriteria = $criteria
        specification = $specification
        specificationPath = $specificationPath
        references = $references
        checkpointKey = Get-PlanCheckpoint $Value['checkpointKey']
    }
}

function Get-RecordIndex($Ledger) {
    $index = [ordered]@{}
    foreach ($row in $Ledger.records) { $index[$row.versions[-1].record.id] = $row }
    $index
}

function Assert-PlanGraph($Index) {
    $edges = @{}
    foreach ($row in $Index.psbase.Values) {
        $plan = $row.versions[-1].record
        $targets = @($plan.dependencies)
        if ($plan.parentId) {
            $parent = $Index[$plan.parentId]
            $expected = if ($plan.kind -ceq 'plan') { 'milestone' } else { 'roadmap' }
            if ($null -eq $parent -or $parent.versions[-1].record.kind -cne $expected) {
                Stop-PlanOperation "A $($plan.kind) parent must be an existing $expected."
            }
            $targets += $plan.parentId
        }
        foreach ($target in $targets) {
            if (-not $Index.Contains($target)) { Stop-PlanOperation 'A dependency references an unknown record.' }
        }
        $edges[$plan.id] = $targets
    }

    # Removing resolved dependencies exposes cycles without recursing through the graph.
    while ($edges.Count) {
        $resolved = @($edges.Keys | Where-Object { -not $edges[$_].Count })
        if (-not $resolved.Count) { Stop-PlanOperation 'The plan hierarchy or dependencies contain a cycle.' }
        foreach ($node in $resolved) { $edges.Remove($node) }
        foreach ($node in @($edges.Keys)) { $edges[$node] = @($edges[$node] | Where-Object { $_ -cnotin $resolved }) }
    }
}

function ConvertTo-ProgressEntry($Value, $Record) {
    Assert-PlanFields $Value $progressFields 'entry'
    $criteria = @($Record.acceptanceCriteria | ForEach-Object { $_.id })
    $evidence = @(foreach ($item in (Get-PlanArray $Value['evidence'] 'evidence')) {
        Assert-PlanFields $item @('criterionId', 'observation', 'result', 'artifact', 'sha256') 'evidence item'
        $criterion = Get-PlanId $item['criterionId'] 'criterionId'
        if ($criterion -cnotin $criteria) { Stop-PlanOperation 'Evidence must refer to a criterion in the observed plan revision.' }
        $artifact = Get-PlanString $item['artifact'] 'artifact' 1024
        if ($artifact) { $artifact = Get-PlanPath $artifact 'artifact' }
        $hash = Get-PlanString $item['sha256'] 'sha256' 64
        if (($artifact -and $hash -notmatch '^[a-f0-9]{64}\z') -or (-not $artifact -and $hash)) {
            Stop-PlanOperation 'An artifact reference requires its SHA-256, and a SHA-256 requires its artifact reference.'
        }
        [ordered]@{
            criterionId = $criterion
            observation = Get-PlanString $item['observation'] 'observation' 4000 -Required
            result = Get-PlanChoice $item['result'] 'result' @('PASS', 'FAIL', 'NOT_RUN', 'BLOCKED')
            artifact = $artifact
            sha256 = $hash.ToLowerInvariant()
        }
    })
    $normalized = [ordered]@{
        id = Get-PlanId $Value['id'] 'entry.id'
        summary = Get-PlanString $Value['summary'] 'entry.summary' 4000 -Required
        status = Get-PlanChoice $Value['status'] 'entry.status' @('in-progress', 'blocked', 'implemented', 'verified')
        checkpointKey = Get-PlanCheckpoint $Value['checkpointKey']
        repositoryRevision = Get-PlanRevision $Value['repositoryRevision'] 'repositoryRevision'
    }
    foreach ($label in @('changes', 'decisions', 'blockers')) {
        $normalized[$label] = @(foreach ($text in (Get-PlanArray $Value[$label] $label)) {
            Get-PlanString $text $label 2000 -Required
        })
    }
    $normalized['evidence'] = $evidence
    $normalized
}

function Get-PlanTimestamp {
    [DateTime]::UtcNow.ToString('o', [Globalization.CultureInfo]::InvariantCulture)
}

function Assert-PlanTimestamp($Value) {
    $observed = [DateTime]::MinValue
    if ($Value -isnot [string] -or -not [DateTime]::TryParseExact($Value, 'o', [Globalization.CultureInfo]::InvariantCulture,
        [Globalization.DateTimeStyles]::RoundtripKind, [ref]$observed) -or $observed.Kind -ne [DateTimeKind]::Utc) {
        Stop-PlanOperation 'Plan ledger has an invalid UTC timestamp.'
    }
}

function Assert-PlanLedger($Ledger) {
    Assert-PlanFields $Ledger @('schemaVersion', 'records', 'progress') 'ledger'
    if ($Ledger['schemaVersion'] -isnot [int] -or $Ledger['schemaVersion'] -ne 1 -or
        $Ledger['records'] -isnot [array] -or $Ledger['progress'] -isnot [array]) {
        Stop-PlanOperation 'Plan ledger schema is unsupported.'
    }
    $ids = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    foreach ($row in $Ledger.records) {
        Assert-PlanFields $row @('versions') 'revision history'
        if ($row['versions'] -isnot [array] -or $row.versions.Count -eq 0) {
            Stop-PlanOperation 'Plan ledger has an empty revision history.'
        }
        $first = $null
        for ($i = 0; $i -lt $row.versions.Count; $i++) {
            $version = $row.versions[$i]
            Assert-PlanFields $version @('revisionNumber', 'savedAt', 'record') 'record version'
            if ($version['revisionNumber'] -isnot [int] -or $version.revisionNumber -ne ($i + 1)) {
                Stop-PlanOperation 'Plan revisions must have consecutive numbers.'
            }
            Assert-PlanTimestamp $version['savedAt']
            $normalized = ConvertTo-PlanRecord $version['record']
            if ($null -eq $first) {
                $first = $normalized
                if (-not $ids.Add($first.id)) { Stop-PlanOperation 'Plan IDs must be unique.' }
            }
            elseif ($normalized.id -cne $first.id -or $normalized.kind -cne $first.kind) {
                Stop-PlanOperation 'Plan ID and kind must remain stable across revisions.'
            }
            $version['record'] = $normalized
        }
    }
    $index = Get-RecordIndex $Ledger
    Assert-PlanGraph $index
    $entryIds = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    foreach ($event in $Ledger.progress) {
        Assert-PlanFields $event @('planId', 'revisionNumber', 'recordedAt', 'entry', 'evidenceBasis') 'progress event'
        $planId = Get-PlanId $event['planId'] 'planId'
        $row = $index[$planId]
        $number = $event['revisionNumber']
        if ($null -eq $row -or $number -isnot [int] -or $number -lt 1 -or $number -gt $row.versions.Count) {
            Stop-PlanOperation 'Progress refers to an unknown plan revision.'
        }
        $record = $row.versions[$number - 1].record
        if ($record.kind -cne 'plan' -or $record.status -cne 'approved') {
            Stop-PlanOperation 'Progress requires a previously approved plan.'
        }
        Assert-PlanTimestamp $event['recordedAt']
        $event['entry'] = ConvertTo-ProgressEntry $event['entry'] $record
        if ($event.Contains('evidenceBasis')) {
            $criteria = @($event.entry.evidence | ForEach-Object { $_.criterionId })
            Assert-PlanFields $event.evidenceBasis $criteria 'recorded evidence basis'
            foreach ($digest in $event.evidenceBasis.psbase.Values) {
                if ($digest -isnot [string] -or $digest -cnotmatch '^[0-9a-f]{64}\z') {
                    Stop-PlanOperation 'A recorded evidence basis must contain SHA-256 digests.'
                }
            }
        }
        if (-not $entryIds.Add("$planId/$($event.entry.id)")) { Stop-PlanOperation 'Progress IDs must be unique within a plan.' }
    }
}

function Get-PlanReferencePaths($Record) {
    foreach ($path in $Record.references) { $path }
    if ($Record.specificationPath) { $Record.specificationPath }
}

function Get-LocalPlanReferences($Ledger, [string]$Root) {
    $references = [Collections.Specialized.OrderedDictionary]::new([StringComparer]::Ordinal)
    foreach ($row in $Ledger.records) {
        foreach ($relative in (Get-PlanReferencePaths $row.versions[-1].record)) {
            if ($references.Contains($relative)) { continue }
            try {
                $path = Resolve-ContinuityFile $Root $relative
                if ([IO.File]::Exists($path) -and [IO.FileInfo]::new($path).Length -le 16MB) {
                    $references[$relative] = @{ source = 'management-worktree'; sha256 = Get-ContinuityFileDigest $path }
                }
                elseif ([IO.Directory]::Exists($path) -or [IO.File]::Exists($path)) {
                    $references[$relative] = @{ source = 'unavailable' }
                }
            }
            catch { $references[$relative] = @{ source = 'unavailable' } }
        }
    }
    $references
}

function Get-PlanState($Repository) {
    $path = Resolve-ContinuityFile $Repository.root $ledgerPath
    $head = Get-ContinuityHead $Repository
    if (-not $head) { Stop-PlanOperation 'The selected Git worktree requires a committed HEAD.' 'BLOCKED' }
    $ref = (Invoke-ContinuityGit $Repository.root @('symbolic-ref', '--quiet', 'HEAD') @(0, 1)).Text.Trim()
    $stage = (Invoke-ContinuityGit $Repository.root @('ls-files', '--stage', '-z', '--', $ledgerPath)).Text
    if ($stage -and $stage -cnotmatch '^100(?:644|755) [a-f0-9]+ 0\tmanagement/development-plans\.json\x00\z') {
        Stop-PlanOperation 'The planning ledger has a Git conflict or unsupported index entry.' 'BLOCKED'
    }

    if ([IO.Directory]::Exists($path)) { Stop-PlanOperation 'The planning ledger path must be a regular file.' 'BLOCKED' }
    $exists = [IO.File]::Exists($path)
    if ($exists) {
        $stream = [IO.File]::Open($path, [IO.FileMode]::Open, [IO.FileAccess]::Read,
            [IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete)
        try {
            try { $raw = Read-PlanText $stream 16MB }
            finally { $stream.Dispose() }
            $ledger = ConvertFrom-PlanJson $raw
            Assert-PlanLedger $ledger
        }
        catch {
            $detail = if ($_.Exception.Data.Contains('PlanStatus')) { $_.Exception.Message }
            else { 'Its structure could not be read.' }
            Stop-PlanOperation "The local planning ledger needs review. $detail" 'BLOCKED'
        }
    }
    else {
        $trackedAtHead = (Invoke-ContinuityGit $Repository.root @('ls-tree', '-z', 'HEAD', '--', $ledgerPath)).Text
        if ($stage -or $trackedAtHead) { Stop-PlanOperation 'The tracked planning ledger is missing from the worktree.' 'BLOCKED' }
        $raw = ''
        $ledger = [ordered]@{ schemaVersion = 1; records = @(); progress = @() }
    }
    $references = Get-LocalPlanReferences $ledger $Repository.root
    $basis = Get-ContinuityValueHash @{
        root = $Repository.root
        references = $references
        head = $head
        ref = $ref
        index = $stage
        bytes = Get-ContinuityTextHash $raw
        exists = $exists
    }
    @{ path = $path; basis = $basis; exists = $exists; ledger = $ledger; references = $references }
}

function Assert-PlanWriteScope($Repository, [bool]$Isolated) {
    $origins = @(Get-ContinuityLocalOrigin $Repository)
    if ($Isolated) {
        if ($origins.Count) { Stop-PlanOperation 'Isolated writes require an originless Git worktree.' 'BLOCKED' }
    }
    else {
        if ($origins.Count -ne 1 -or $origins[0] -notmatch '^(?:https://github\.com/|git@github\.com:|ssh://git@github\.com/)cirnetlab/cirnet-(?:testing|rules)(?:\.git)?/?\z') {
            Stop-PlanOperation 'Writes require the verified CIRNET Testing Git origin or an explicit isolated worktree.' 'BLOCKED'
        }
        $marker = Invoke-ContinuityGit $Repository.root @('ls-tree', '-z', 'HEAD', '--', 'management/context/migration-manifest.json')
        if ($marker.Text -cnotmatch '^100644 blob [a-f0-9]+\tmanagement/context/migration-manifest\.json\x00\z') {
            Stop-PlanOperation 'The selected checkout lacks the committed staged Context manifest.' 'BLOCKED'
        }
    }
    $ignored = Invoke-ContinuityGit $Repository.root @('check-ignore', '--no-index', '--quiet', '--', "./$ledgerPath") @(0, 1)
    if ($ignored.Code -eq 0) { Stop-PlanOperation 'The staged planning ledger must remain Git-trackable.' 'BLOCKED' }
}

function Lock-PlanWorktree([string]$Root) {
    $key = if ($IsWindows) { $Root.ToUpperInvariant() } else { $Root }
    $hash = Get-ContinuityTextHash $key
    $mutex = [Threading.Mutex]::new($false, "cirnet-development-plans-$hash")
    try {
        try { $acquired = $mutex.WaitOne(5000) }
        catch [Threading.AbandonedMutexException] { $acquired = $true }
        if (-not $acquired) { Stop-PlanOperation 'Another planning operation owns this worktree. Refresh and retry.' 'BLOCKED' }
        $mutex
    }
    catch { $mutex.Dispose(); throw }
}

function Write-PlanState($Repository, $State) {
    $contents = $utf8.GetBytes((ConvertTo-Json -InputObject $State.ledger -Depth 16) + [char]10)
    if ($contents.Length -gt 16MB) { Stop-PlanOperation 'The planning ledger has reached its size limit.' 'BLOCKED' }
    $directory = [IO.Path]::GetDirectoryName($State.path)
    [void][IO.Directory]::CreateDirectory($directory)
    $target = Resolve-ContinuityFile $Repository.root $ledgerPath
    $staged = [IO.Path]::Combine($directory, ".development-plans-$([guid]::NewGuid().ToString('N')).tmp")
    $opened = $false
    try {
        $stream = [IO.File]::Open($staged, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
        $opened = $true
        try {
            $stream.Write($contents, 0, $contents.Length)
            $stream.Flush($true)
        }
        finally { $stream.Dispose() }
        if ((Get-PlanState $Repository).basis -cne $State.basis) {
            Stop-PlanOperation 'The ledger or Git basis changed during the write. Refresh and retry.' 'BLOCKED'
        }
        [IO.File]::Move($staged, $target, $State.exists)
        $opened = $false
    }
    finally {
        if ($opened) { [IO.File]::Delete($staged) }
    }
    Get-PlanState $Repository
}

function Get-SortedPlanValues([string[]]$Values) {
    $orderedValues = [string[]]@($Values)
    [Array]::Sort($orderedValues, [StringComparer]::Ordinal)
    return ,$orderedValues
}

function Get-PlanReferenceProvenance($Record, $Local) {
    $provenance = [Collections.Specialized.OrderedDictionary]::new([StringComparer]::Ordinal)
    foreach ($path in (Get-PlanReferencePaths $Record)) {
        $provenance[$path] = if ($Local.Contains($path)) { $Local[$path] }
        elseif ($Record.repository -and $Record.revision) {
            @{ source = 'declared-repository-revision'; repository = $Record.repository; revision = $Record.revision }
        }
        else { @{ source = 'unavailable' } }
    }
    $provenance
}

function Get-PlanDependencyMaterials($Record, $Index, $Local) {
    $materials = [ordered]@{}
    $pending = [Collections.Generic.Queue[string]]::new()
    foreach ($dependency in $Record.dependencies) { $pending.Enqueue($dependency) }
    while ($pending.Count) {
        $id = $pending.Dequeue()
        if ($materials.Contains($id)) { continue }
        $dependency = $Index[$id].versions[-1].record
        $requirements = [ordered]@{}
        $criteria = [ordered]@{}
        foreach ($item in $dependency.requirements) { $requirements[$item.id] = $item.text }
        foreach ($item in $dependency.acceptanceCriteria) {
            $criteria[$item.id] = @{ text = $item.text; requirementIds = Get-SortedPlanValues $item.requirementIds }
        }
        $materials[$id] = @{
            status = $dependency.status
            scope = $dependency.scope
            repository = $dependency.repository
            revision = $dependency.revision
            paths = Get-SortedPlanValues $dependency.paths
            description = $dependency.description
            specification = $dependency.specification
            references = Get-PlanReferenceProvenance $dependency $Local
            dependencies = Get-SortedPlanValues $dependency.dependencies
            requirements = $requirements
            criteria = $criteria
        }
        foreach ($nested in $dependency.dependencies) { $pending.Enqueue($nested) }
    }
    $materials
}

function Get-PlanEvidenceBasis($Record, $Index, $Local) {
    $basis = [ordered]@{}
    if ($Record.status -cne 'approved' -or $Record.kind -cne 'plan') { return $basis }
    $scope = @{
        scope = $Record.scope
        repository = $Record.repository
        revision = $Record.revision
        paths = Get-SortedPlanValues $Record.paths
        dependencies = Get-SortedPlanValues $Record.dependencies
        description = $Record.description
        specification = $Record.specification
        references = Get-SortedPlanValues @(Get-PlanReferencePaths $Record)
    }
    if ($null -ne $Local) {
        $planReferences = Get-PlanReferenceProvenance $Record $Local
        $dependencyMaterials = Get-PlanDependencyMaterials $Record $Index $Local
        $allReferences = @($planReferences.psbase.Values)
        foreach ($material in $dependencyMaterials.psbase.Values) {
            $allReferences += @($material.references.psbase.Values)
        }
        if ($allReferences | Where-Object { $_.source -ceq 'unavailable' } | Select-Object -First 1) { return $basis }
        $scope['referenceProvenance'] = $planReferences
        $scope['dependencyMaterials'] = $dependencyMaterials
    }
    foreach ($criterion in $Record.acceptanceCriteria) {
        $requirements = [ordered]@{}
        foreach ($requirement in $Record.requirements) {
            if (-not $criterion.requirementIds.Count -or $requirement.id -cin $criterion.requirementIds) {
                $requirements[$requirement.id] = $requirement.text
            }
        }
        $basis[$criterion.id] = Get-ContinuityValueHash @{ scope = $scope; criterion = $criterion.text; requirements = $requirements }
    }
    $basis
}

function Get-PlanVersionMeta($Version, $Index, $Local) {
    [ordered]@{
        revisionNumber = $Version.revisionNumber
        savedAt = $Version.savedAt
        evidenceBasis = Get-PlanEvidenceBasis $Version.record $Index $Local
        referenceProvenance = Get-PlanReferenceProvenance $Version.record $Local
    }
}

function Get-PlanAmendment($Row) {
    if ($Row.versions.Count -lt 2) { return $null }
    $previous = $Row.versions[-2]
    $current = $Row.versions[-1]
    $before = Get-PlanEvidenceBasis $previous.record
    $after = Get-PlanEvidenceBasis $current.record
    [ordered]@{
        fromRevision = $previous.revisionNumber
        toRevision = $current.revisionNumber
        changedCriteria = @($before.psbase.Keys | Where-Object { $after.Contains($_) -and $before[$_] -cne $after[$_] })
        addedCriteria = @($after.psbase.Keys | Where-Object { -not $before.Contains($_) })
        removedCriteria = @($before.psbase.Keys | Where-Object { -not $after.Contains($_) })
    }
}

function Get-PlanProgressView($State, $Index, $PlanIds) {
    $current = @{}
    for ($i = $State.ledger.progress.Count - 1; $i -ge 0; $i--) {
        $event = $State.ledger.progress[$i]
        $planId = $event.planId
        if ($null -ne $PlanIds -and $planId -cnotin $PlanIds) { continue }
        if (-not $current.ContainsKey($planId)) {
            $current[$planId] = Get-PlanEvidenceBasis $Index[$planId].versions[-1].record $Index $State.references
        }
        $approvedRevision = $Index[$planId].versions[$event.revisionNumber - 1].record.revision
        $evidence = @(foreach ($observation in $event.entry.evidence) {
            $id = $observation.criterionId
            $recorded = if ($event.Contains('evidenceBasis')) { $event.evidenceBasis[$id] }
            $applicable = $null -ne $recorded -and $current[$planId][$id] -ceq $recorded
            $basisStatus = if ($applicable) { 'current' } elseif ($recorded) { 'stale' } else { 'not-recorded' }
            [ordered]@{
                criterionId = $id
                observation = $observation.observation
                result = $observation.result
                artifact = $observation.artifact
                sha256 = $observation.sha256
                evidenceBasis = $recorded
                applicable = $applicable
                basisStatus = $basisStatus
                provenance = [ordered]@{
                    source = 'self-reported'
                    approvedRevision = $approvedRevision
                    reportedRevision = $event.entry.repositoryRevision
                    artifactStatus = if ($observation.artifact) { 'declared-sha256' } else { 'unattached' }
                }
            }
        })
        [ordered]@{
            planId = $planId
            revisionNumber = $event.revisionNumber
            recordedAt = $event.recordedAt
            entry = $event.entry
            evidence = $evidence
        }
    }
}

function Get-PlanReadResult($State, $Index, [string]$Id, [bool]$Context) {
    $row = $Index[$Id]
    if ($null -eq $row) { Stop-PlanOperation 'The requested planning record was not found.' 'BLOCKED' }
    $latest = $row.versions[-1]
    $record = $latest.record
    if ($Context -and $record.status -cne 'approved') {
        Stop-PlanOperation 'Context requires an approved planning record.' 'BLOCKED'
    }
    $result = [ordered]@{
        authority = 'staged-authoring'
        sourcePath = $ledgerPath
        basis = $State.basis
        record = $record
        recordMeta = Get-PlanVersionMeta $latest $Index $State.references
        amendment = Get-PlanAmendment $row
        history = @(for ($i = 0; $i -lt $row.versions.Count - 1; $i++) { $row.versions[$i] })
    }
    $planIds = @($Id)
    if ($Context) {
        $plans = @(foreach ($candidate in $Index.psbase.Values) {
            $possible = $candidate.versions[-1].record
            if ($possible.kind -cne 'plan' -or $possible.status -cne 'approved') { continue }
            $ancestor = $possible
            while ($null -ne $ancestor) {
                if ($ancestor.id -ceq $Id) { $possible; break }
                $ancestor = if ($ancestor.parentId) { $Index[$ancestor.parentId].versions[-1].record }
            }
        })
        $plans = @($plans | Sort-Object -Property { $_.order }, { $_.id })
        $planIds = @($plans | ForEach-Object { $_.id })
        $result['approvedPlans'] = $plans
        $result['approvedScope'] = if ($record.kind -ceq 'plan') {
            [ordered]@{ repository = $record.repository; revision = $record.revision; paths = $record.paths }
        }
        $result['references'] = $record.references
        $result['dependencies'] = @(foreach ($key in $record.dependencies) { $Index[$key].versions[-1].record })
    }
    $result['progress'] = @(Get-PlanProgressView $State $Index $planIds)
    $result['affectedEvidence'] = @(foreach ($event in $result.progress) {
        foreach ($item in $event.evidence) {
            if (-not $item.applicable) {
                [ordered]@{ planId = $event.planId; progressId = $event.entry.id; criterionId = $item.criterionId; evidenceBasis = $item.evidenceBasis }
            }
        }
    })
    if ($Context) {
        $result['checkpointKey'] = $record.checkpointKey
        foreach ($event in $result.progress) {
            if ($event.planId -ceq $Id -and $event.entry.checkpointKey) {
                $result['checkpointKey'] = $event.entry.checkpointKey
                break
            }
        }
    }
    $result
}

function Assert-PlanBasis($Request, $State) {
    if ($Request['basis'] -isnot [string] -or $Request['basis'] -cne $State.basis) {
        Stop-PlanOperation 'The ledger or Git basis changed. Refresh and retry against the exact current basis.' 'BLOCKED'
    }
}

function Invoke-PlanAction($Repository, [string]$Action, $Request, [bool]$Owner, [bool]$Isolated) {
    switch ($Action) {
        'Save' {
            Assert-PlanFields $Request @('basis', 'confirmOwner', 'record') 'Save request'
            if ($Request.Contains('confirmOwner') -and $Request['confirmOwner'] -isnot [bool]) {
                Stop-PlanOperation 'confirmOwner must be a boolean.'
            }
            if (-not ($Owner -or $Request['confirmOwner'])) {
                Stop-PlanOperation 'Saving an owner revision requires explicit owner confirmation.' 'BLOCKED'
            }
        }
        'RecordProgress' {
            Assert-PlanFields $Request @('id', 'basis', 'entry') 'RecordProgress request'
            Assert-PlanFields $Request['entry'] $progressFields 'entry'
        }
        { $_ -in @('Read', 'Context') } { Assert-PlanFields $Request @('id') "$Action request" }
    }
    $writes = $Action -in @('Save', 'RecordProgress')
    $mutex = if ($writes) { Lock-PlanWorktree $Repository.root }
    try {
        if ($writes) { Assert-PlanWriteScope $Repository $Isolated }
        $state = Get-PlanState $Repository
        $index = Get-RecordIndex $state.ledger

        switch ($Action) {
            'List' {
                return [ordered]@{
                    authority = 'staged-authoring'
                    sourcePath = $ledgerPath
                    basis = $state.basis
                    records = @(
                        foreach ($version in ($index.psbase.Values | ForEach-Object { $_.versions[-1] } | Sort-Object -Property { $_.record.order }, { $_.record.id })) {
                            $summary = [ordered]@{}
                            foreach ($field in $recordFields) { $summary[$field] = $version.record[$field] }
                            $summary['meta'] = Get-PlanVersionMeta $version $index $state.references
                            $summary
                        }
                    )
                    progress = @(Get-PlanProgressView $state $index $null)
                }
            }
            'Save' {
                Assert-PlanBasis $Request $state
                $record = ConvertTo-PlanRecord $Request['record']
                $id = $record.id
                $row = $index[$id]
                if ($null -eq $row) {
                    $row = [ordered]@{ versions = @() }
                    $state.ledger.records += $row
                    $index[$id] = $row
                }
                else {
                    $latest = $row.versions[-1].record
                    if ($latest.kind -cne $record.kind) { Stop-PlanOperation 'An existing record cannot change kind.' }
                    if ((Get-ContinuityValueHash $latest) -ceq (Get-ContinuityValueHash $record)) {
                        return Get-PlanReadResult $state $index $id $false
                    }
                }
                $row.versions += [ordered]@{ revisionNumber = $row.versions.Count + 1; savedAt = Get-PlanTimestamp; record = $record }
                Assert-PlanGraph $index
            }
            'RecordProgress' {
                $id = Get-PlanId $Request['id'] 'id'
                $row = $index[$id]
                if ($null -eq $row) { Stop-PlanOperation 'The requested plan was not found.' 'BLOCKED' }
                $entryId = Get-PlanId $Request['entry']['id'] 'entry.id'
                foreach ($event in $state.ledger.progress) {
                    if ($event.planId -cne $id -or $event.entry.id -cne $entryId) { continue }
                    $retry = ConvertTo-ProgressEntry $Request['entry'] $row.versions[$event.revisionNumber - 1].record
                    if ((Get-ContinuityValueHash $retry) -ceq (Get-ContinuityValueHash $event.entry)) {
                        return Get-PlanReadResult $state $index $id $false
                    }
                    Stop-PlanOperation 'This progress ID has already been recorded with different contents.' 'BLOCKED'
                }
                Assert-PlanBasis $Request $state
                $latest = $row.versions[-1]
                if ($latest.record.kind -cne 'plan' -or $latest.record.status -cne 'approved') {
                    Stop-PlanOperation 'Progress requires a current approved plan.' 'BLOCKED'
                }
                $entry = ConvertTo-ProgressEntry $Request['entry'] $latest.record
                $currentBasis = Get-PlanEvidenceBasis $latest.record $index $state.references
                $evidenceBasis = [ordered]@{}
                foreach ($observation in $entry.evidence) {
                    if ($currentBasis.Contains($observation.criterionId)) {
                        $evidenceBasis[$observation.criterionId] = $currentBasis[$observation.criterionId]
                    }
                }
                $state.ledger.progress += [ordered]@{
                    planId = $id
                    revisionNumber = $latest.revisionNumber
                    recordedAt = Get-PlanTimestamp
                    evidenceBasis = $evidenceBasis
                    entry = $entry
                }
            }
            default { return Get-PlanReadResult $state $index (Get-PlanId $Request['id'] 'id') ($Action -ceq 'Context') }
        }
        $saved = Write-PlanState $Repository $state
        Get-PlanReadResult $saved (Get-RecordIndex $saved.ledger) $id $false
    }
    finally {
        if ($null -ne $mutex) {
            try { $mutex.ReleaseMutex() }
            finally { $mutex.Dispose() }
        }
    }
}

Export-ModuleMember -Function Stop-PlanOperation, ConvertFrom-PlanJson, Read-PlanText, Invoke-PlanAction
