#requires -Version 7.0
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Invoke-CirnetControlledProcess {
    param(
        [Parameter(Mandatory)][Diagnostics.ProcessStartInfo]$Info,
        [Parameter(Mandatory)][int]$TimeoutSeconds,
        [int]$StdoutLimit = 0,
        [int]$StderrLimit = 0
    )
    try {
        if (-not ('Cirnet.ControlledProcess' -as [type])) {
            Add-Type -LiteralPath (Join-Path $PSScriptRoot 'ControlledProcess.cs')
        }
    }
    catch {
        return [pscustomobject]@{ State = 'StartFailed' }
    }

    $worker = Join-Path $PSScriptRoot 'controlled-process-linux.ps1'
    $shell = Join-Path $PSHOME 'pwsh'
    $operation = [Cirnet.ControlledProcess]::new($Info, $TimeoutSeconds, $StdoutLimit, $StderrLimit, $shell, $worker)
    try {
        $clock = [Diagnostics.Stopwatch]::StartNew()
        while (-not $operation.IsCompleted -and $clock.Elapsed.TotalSeconds -lt ($TimeoutSeconds + 20)) {
            Start-Sleep -Milliseconds 15
        }
        if (-not $operation.IsCompleted) { $operation.Cancel() }
        $operation.GetResult()
    }
    finally {
        # PowerShell interruption stops the polling pipeline. Cleanup is independent of it.
        $operation.Cancel()
        $operation.Dispose()
    }
}

Export-ModuleMember -Function Invoke-CirnetControlledProcess
