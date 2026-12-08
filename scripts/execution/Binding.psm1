#requires -Version 7.0
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot '../shared/Bundle.psm1')
Import-Module (Join-Path $PSScriptRoot '../shared/ControlledProcess.psm1')
Import-Module (Join-Path $PSScriptRoot '../continuity/Repository.psm1')

$utf8 = [Text.UTF8Encoding]::new($false, $true)
$target = 'src/implementation.txt'

function Get-ExecutionFixtureRoot([string]$Path) {
    if (![IO.Path]::IsPathFullyQualified($Path) -or ($IsWindows -and $Path -match '^[\\/]{2}')) {
        throw 'Select an absolute local fixture path.'
    }
    # Windows can return the temp path with a package component in different
    # casing. Resolve its filesystem spelling before the strict Bundle checks.
    $root = Resolve-CirnetRoot -Path (Get-Item -LiteralPath $Path).FullName
    $temp = Resolve-CirnetRoot -Path (Get-Item -LiteralPath ([IO.Path]::GetTempPath())).FullName
    if ($root -eq $temp -or !(Test-ContinuityInside $temp $root) -or
        ![IO.Directory]::Exists($root) -or ($IsWindows -and $root -match '^[\\/]{2}')) {
        throw 'Select an existing local fixture path below the OS temporary directory.'
    }
    $root
}

function Read-ExecutionText([string]$Path, [int]$Limit = 16384) {
    $file = [IO.FileInfo]::new((Resolve-CirnetRoot -Path $Path))
    if (!$file.Exists -or $file.LinkType -or $file.Length -gt $Limit) {
        throw 'Execution input must be a bounded regular local file without links.'
    }
    $stream = $file.OpenRead()
    try {
        $bytes = [byte[]]::new([int]$file.Length)
        $stream.ReadExactly($bytes)
        if ($stream.ReadByte() -ne -1) { throw 'Execution input size changed during inspection.' }
        $utf8.GetString($bytes)
    }
    finally { $stream.Dispose() }
}

function Get-ExecutionBytes([string]$Value) {
    ,$utf8.GetBytes($Value)
}

function Get-ExecutionBinding([string]$Path, [string]$Origin) {
    $root = Get-ExecutionFixtureRoot $Path
    $repo = Get-ContinuityRepository $root
    $expectedGit = Resolve-CirnetPath $root '.git'
    $origins = @(Get-ContinuityLocalOrigin $repo)
    if ($repo.gitDirectory -cne $expectedGit -or $repo.commonDirectory -cne $expectedGit -or
        ![IO.Directory]::Exists($expectedGit) -or $origins.Count -ne 1 -or $origins[0] -cne $Origin) {
        throw 'Execution requires a disposable standalone Git worktree with its prescribed fixture origin.'
    }
    $repo
}

function Get-ExecutionBindings([string]$BindingsFile, [string]$Fixture) {
    $path = Resolve-CirnetRoot -Path $BindingsFile
    if (!(Test-ContinuityInside ([IO.Path]::GetDirectoryName($Fixture)) $path)) {
        throw 'Place the fixture bindings file with the isolated fixture.'
    }
    $config = Read-ExecutionText $path | ConvertFrom-Json -AsHashtable -ErrorAction Stop
    if ($config -isnot [Collections.IDictionary] -or $config.Count -ne 2 -or
        $config.schemaVersion -ne 1 -or $config.worktrees -isnot [Collections.IDictionary] -or
        $config.worktrees.Count -ne 2) {
        throw 'Expected the v1 fixture bindings manifest with two worktrees.'
    }
    $result = [ordered]@{}
    foreach ($side in 'rules','consumer') {
        $id = 'FIX-' + $side.ToUpperInvariant()
        $value = $config.worktrees[$id]
        if ($value -isnot [string]) { throw 'The fixture bindings manifest is missing a worktree.' }
        $repo = Get-ExecutionBinding $value "https://fixture.invalid/$side"
        if (!(Test-ContinuityInside ([IO.Path]::GetDirectoryName($Fixture)) $repo.root) -or
            (Test-ContinuityInside $Fixture $repo.root) -or (Test-ContinuityInside $repo.root $Fixture)) {
            throw 'Bind a disposable checkout beside this fixture.'
        }
        $result[$id] = $repo
    }
    if ((Test-ContinuityInside $result['FIX-RULES'].root $result['FIX-CONSUMER'].root) -or
        (Test-ContinuityInside $result['FIX-CONSUMER'].root $result['FIX-RULES'].root)) {
        throw 'Fixture worktrees must be disjoint.'
    }
    $result
}

function Lock-ExecutionWorktrees([string[]]$Paths) {
    $keys = @($Paths | ForEach-Object {
        if ($IsWindows) { $_.ToUpperInvariant() } else { $_ }
    } | Sort-Object -CaseSensitive -Unique)
    $held = [Collections.Generic.List[Threading.Mutex]]::new()
    try {
        foreach ($key in $keys) {
            $hash = Get-ContinuityTextHash $key
            $mutex = [Threading.Mutex]::new($false, "cirnet-execution-$hash")
            try {
                try { $acquired = $mutex.WaitOne(750) }
                catch [Threading.AbandonedMutexException] { $acquired = $true }
                if (!$acquired) { throw 'A conflicting execution owns the fixture or worktree.' }
                $held.Add($mutex)
            }
            catch { $mutex.Dispose(); throw }
        }
        ,$held
    }
    catch { Unlock-ExecutionWorktrees $held; throw }
}

function Unlock-ExecutionWorktrees($Locks) {
    foreach ($mutex in $Locks) {
        try { $mutex.ReleaseMutex() }
        finally { $mutex.Dispose() }
    }
}

function Get-ExecutionWorktreeState($Repository, [string]$Revision, [string]$TaskId, [switch]$Implemented) {
    $snapshot = Get-ContinuityGitSnapshot $Repository
    if ($snapshot.head -cne $Revision -or !$snapshot.branch -or $snapshot.Contains('unmerged') -or
        $snapshot.staged.Count -or $snapshot.untracked.Count -or !$snapshot.files.Contains($target)) {
        throw 'Worktree conflict or revision mismatch. Reconcile existing Git state before execution.'
    }
    $expected = if ($Implemented) { "implemented $TaskId`n" } else { "pending`n" }
    $expectedStatus = if ($Implemented) { $snapshot.unstaged.Count -eq 1 -and $snapshot.unstaged[0] -ceq $target }
        else { $snapshot.unstaged.Count -eq 0 }
    $file = Resolve-ContinuityFile $Repository.root $target
    if (!$expectedStatus -or (Read-ExecutionText $file 1024) -cne $expected) {
        throw 'Worktree content differs from the authorized fixture boundary.'
    }
    $snapshot
}

function Invoke-ExecutionEngine([string]$Engine, [string]$WorkingDirectory, [string[]]$Arguments) {
    $info = [Diagnostics.ProcessStartInfo]::new($Engine)
    $info.WorkingDirectory = $WorkingDirectory
    $info.UseShellExecute = $false
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    foreach ($name in @($info.Environment.Keys)) {
        if ($name -match '^(GIT_|CODEX_|CLAUDE_|ANTHROPIC_|OPENAI_|GH_|GITHUB_)') {
            [void]$info.Environment.Remove($name)
        }
    }
    foreach ($argument in @('--json') + $Arguments) { $info.ArgumentList.Add($argument) }
    $result = Invoke-CirnetControlledProcess -Info $info -TimeoutSeconds 15 -StdoutLimit 1MB -StderrLimit 4096
    if ($result.State -ne 'Finished') { throw "Task Engine subprocess stopped ($($result.State))." }
    if ($result.StdoutOverflow -or $result.StderrOverflow) { throw 'Task Engine subprocess exceeded its output limit.' }
    if ($result.ExitCode -ne 0) { throw "Task Engine rejected the request (exit $($result.ExitCode))." }
    $response = $utf8.GetString($result.Stdout) | ConvertFrom-Json -AsHashtable -ErrorAction Stop
    if ($response.schemaVersion -ne 1 -or $response.revision -cnotmatch '^[a-f0-9]{40}([a-f0-9]{24})?\z') {
        throw 'Invalid Task Engine response.'
    }
    $response
}

Export-ModuleMember -Function Get-ExecutionFixtureRoot, Read-ExecutionText, Get-ExecutionBytes, Get-ExecutionBindings,
    Get-ExecutionBinding, Lock-ExecutionWorktrees, Unlock-ExecutionWorktrees, Get-ExecutionWorktreeState, Invoke-ExecutionEngine
