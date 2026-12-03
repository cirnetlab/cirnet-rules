#requires -Version 7.0
param([Parameter(Mandatory)][string]$PipeName)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Add-Type -LiteralPath (Join-Path $PSScriptRoot 'ControlledProcess.cs')
exit [Cirnet.ControlledProcess]::RunLinuxWorker($PipeName)
