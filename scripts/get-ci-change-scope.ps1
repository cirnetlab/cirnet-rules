#requires -Version 7.0
[CmdletBinding()]
param(
    [string]$Repository = (Get-Location).ProviderPath,
    [string]$Base,
    [string]$Head
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false

# Only the active ledger is data-only. Context snapshots also feed technical and packaging checks.
$ledger = 'management/development-plans.json'
if ($Base -cnotmatch '^[a-f0-9]{40}\z' -or $Head -cnotmatch '^[a-f0-9]{40}\z' -or $Base -ceq $Head) {
    return 'technical'
}
git -C $Repository --no-replace-objects merge-base --is-ancestor $Base $Head 2>$null
if ($LASTEXITCODE -ne 0) { return 'technical' }

$arguments = @('log', '--format=', '--name-only', '--no-renames', '--no-ext-diff',
    '--diff-merges=first-parent', "$Base..$Head", '--')
$changed = @(git -C $Repository --no-replace-objects @arguments 2>$null)
if ($LASTEXITCODE -ne 0) { return 'technical' }
$paths = @($changed | Where-Object { $_ } | Sort-Object -CaseSensitive -Unique)
if ($paths.Count -ne 1 -or $paths[0] -cne $ledger) { return 'technical' }

# A missing, replaced or newly introduced ledger needs the regular gates.
foreach ($revision in @($Base, $Head)) {
    $entry = git -C $Repository --no-replace-objects ls-tree $revision -- $ledger 2>$null
    if ($LASTEXITCODE -ne 0 -or $entry -cnotmatch '^100644 blob [a-f0-9]{40}\tmanagement/development-plans\.json\z') {
        return 'technical'
    }
}
'management'
