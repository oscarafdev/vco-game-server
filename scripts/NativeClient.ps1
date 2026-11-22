param([ValidateSet('Start', 'Stop')][string]$Action = 'Start')
$ErrorActionPreference = 'Stop'
$workspaceRoot = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$clientRoot = Join-Path $workspaceRoot 'Client/voyage'
$executable = Join-Path $clientRoot 'Core.exe'
$loginPath = Join-Path $clientRoot 'login.ini'
$statePath = Join-Path $workspaceRoot '.itconfig/cpp-migration/native-qa.json'

if ($Action -eq 'Start') {
    foreach ($directory in @((Split-Path $statePath -Parent), (Join-Path $workspaceRoot '.itconfig/backups'))) {
        New-Item -ItemType Directory -Path $directory -Force | Out-Null
    }
    if (Get-CimInstance Win32_Process | Where-Object { $_.ExecutablePath -eq $executable }) {
        throw 'The original client is already open; select that window before starting another client.'
    }
    if (Test-Path -LiteralPath $statePath) {
        $previous = Get-Content -LiteralPath $statePath -Raw | ConvertFrom-Json
        if ($previous.Active) { throw 'Previous QA configuration is still active; restore it with Stop first.' }
    }
    $backupPath = Join-Path $workspaceRoot ('.itconfig/backups/login-cpp-native-' + [Guid]::NewGuid().ToString('N') + '.ini')
    Copy-Item -LiteralPath $loginPath -Destination $backupPath
    $originalHash = (Get-FileHash -LiteralPath $loginPath -Algorithm SHA256).Hash
    $qaConfig = "[0]`r`nip=127.0.0.1`r`nip0=127.0.0.1`r`nport=17300`r`ndesc=VCOnline C++ QA`r`nhelp=Servidor C++ aislado`r`nhelpcolor=255,0,255,255`r`nbackcolor=175,25,25,25`r`n"
    [IO.File]::WriteAllText($loginPath, $qaConfig, [Text.Encoding]::ASCII)
    $state = [ordered]@{ Active = $true; Executable = $executable; Backup = $backupPath; OriginalHash = $originalHash; QaHash = (Get-FileHash -LiteralPath $loginPath -Algorithm SHA256).Hash; ProcessId = 0; StartedUtc = '' }
    $state | ConvertTo-Json | Set-Content -LiteralPath $statePath -Encoding utf8
    $qaProcess = Start-Process -FilePath $executable -ArgumentList '$' -WorkingDirectory $clientRoot -PassThru
    $state.ProcessId = $qaProcess.Id
    $state.StartedUtc = $qaProcess.StartTime.ToUniversalTime().ToString('o')
    $state | ConvertTo-Json | Set-Content -LiteralPath $statePath -Encoding utf8
    Write-Output "Started isolated native QA client PID $($qaProcess.Id). Restore with Cpp-NativeQA.ps1 Stop."
    return
}

if (-not (Test-Path -LiteralPath $statePath)) { throw 'No native QA state was recorded.' }
$state = Get-Content -LiteralPath $statePath -Raw | ConvertFrom-Json
if (-not $state.Active) { Write-Output 'Native QA configuration is already restored.'; return }
if ($state.ProcessId -gt 0) {
    $qaProcess = Get-Process -Id $state.ProcessId -ErrorAction SilentlyContinue
    if ($qaProcess) {
        $recordedStart = ([datetime]$state.StartedUtc).ToUniversalTime()
        if ($qaProcess.Path -ne $executable -or $qaProcess.StartTime.ToUniversalTime().Ticks -ne $recordedStart.Ticks) {
            throw 'Recorded PID now belongs to another process; refusing to stop it.'
        }
        Stop-Process -Id $qaProcess.Id
    }
}
$currentHash = (Get-FileHash -LiteralPath $loginPath -Algorithm SHA256).Hash
if ($currentHash -ne $state.QaHash -and $currentHash -ne $state.OriginalHash) {
    throw 'login.ini changed during QA; preserve that change before restoring.'
}
if ((Get-FileHash -LiteralPath $state.Backup -Algorithm SHA256).Hash -ne $state.OriginalHash) {
    throw 'Native QA backup hash does not match.'
}
Copy-Item -LiteralPath $state.Backup -Destination $loginPath
$state.Active = $false
$state | ConvertTo-Json | Set-Content -LiteralPath $statePath -Encoding utf8
Write-Output "Native QA client stopped and login.ini restored: $($state.OriginalHash)"
