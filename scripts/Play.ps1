$ErrorActionPreference = 'Stop'
$launcher = Join-Path $PSScriptRoot 'NativeClient.ps1'
$workspaceRoot = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$statePath = Join-Path $workspaceRoot '.itconfig/cpp-migration/native-qa.json'
& $launcher -Action Start
try {
    $state = Get-Content -LiteralPath $statePath -Raw | ConvertFrom-Json
    $clientProcess = Get-Process -Id $state.ProcessId -ErrorAction SilentlyContinue
    if ($clientProcess) { $clientProcess.WaitForExit() }
} finally {
    & $launcher -Action Stop
}
