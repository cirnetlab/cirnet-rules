#requires -Version 7.0
param([Parameter(Mandatory)][string]$PipeName)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$assembly = [Reflection.Assembly]::Load([Convert]::FromBase64String($env:CIRNET_PROCESS_WORKER_ASSEMBLY))
$workerType = $assembly.GetType($env:CIRNET_PROCESS_WORKER_TYPE, $true)
exit $workerType::RunLinuxWorker($PipeName)
