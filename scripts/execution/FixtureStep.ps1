#requires -Version 7.0
[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateSet('Implement','Verify')][string]$Action,
    [Parameter(Mandatory)][string]$ContextBase64,
    [Parameter(Mandatory)][ValidatePattern('^[0-9a-f]{64}$')][string]$ContextSha256
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'Binding.psm1')
Import-Module (Join-Path $PSScriptRoot '../shared/Bundle.psm1')
Import-Module (Join-Path $PSScriptRoot '../continuity/Checkpoint.psm1')

# This trusted fixture adapter has two fixed operations. Context data cannot
# select an executable, an arbitrary output path, or a real provider.
$bytes = [Convert]::FromBase64String($ContextBase64)
if ($bytes.Length -gt 10000 -or (Get-CirnetPayloadHash $bytes) -cne $ContextSha256) {
    throw 'Execution context digest mismatch.'
}
$text = [Text.UTF8Encoding]::new($false, $true).GetString($bytes)
Assert-NoCredential $text
$context = $text | ConvertFrom-Json -AsHashtable
$root = Get-ExecutionFixtureRoot ([Environment]::CurrentDirectory)
$expectedRepo = switch -CaseSensitive ($context.context.task.id) {
    'FIX-PREREQUISITE' { 'FIX-RULES' }
    'FIX-DEPENDENT' { 'FIX-CONSUMER' }
    default { throw 'Unknown synthetic task.' }
}
if ($context.schemaVersion -ne 1 -or $context.authority -cne 'synthetic-fixture-only' -or
    $context.worktree -cne $root -or $context.context.task.state -cne 'ready' -or
    $context.context.canBeginFixtureWork -ne $true -or
    $context.context.repositories.Count -ne 1 -or $context.context.repositories[0].id -cne $expectedRepo -or
    $context.context.writableScope.Count -ne 1 -or $context.context.writableScope[0] -cne "${expectedRepo}:src") {
    throw 'Fixture execution context is outside the authorized binding or scope.'
}

$target = Resolve-CirnetPath $root 'src/implementation.txt'
$implementation = "implemented $($context.context.task.id)`n"
if ($Action -ceq 'Verify') {
    if ((Read-ExecutionText $target 1024) -cne $implementation) { throw 'Synthetic fixture verification failed.' }
    return
}
if ((Read-ExecutionText $target 1024) -cne "pending`n") {
    throw 'Synthetic fixture edit requires the unchanged initial content.'
}
$stage = Resolve-CirnetPath $root ('src/.cirnet-edit-' + [guid]::NewGuid().ToString('N'))
$owned = $false
try {
    $stream = [IO.File]::Open($stage, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
    $owned = $true
    try {
        $content = Get-ExecutionBytes $implementation
        $stream.Write($content)
        $stream.Flush($true)
    }
    finally { $stream.Dispose() }
    if ((Read-ExecutionText $target 1024) -cne "pending`n") { throw 'Fixture edit conflicted before publication.' }
    [IO.File]::Move($stage, $target, $true)
    $owned = $false
}
finally {
    if ($owned) { [IO.File]::Delete($stage) }
}
