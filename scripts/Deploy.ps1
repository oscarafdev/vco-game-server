param([switch]$Watch)
$ErrorActionPreference = 'Stop'
$sourceRoot = Split-Path $PSScriptRoot -Parent

function Invoke-Compose {
    param([string[]]$ComposeArguments)
    & docker compose @ComposeArguments
    if ($LASTEXITCODE -ne 0) { throw "Compose failed: $($ComposeArguments -join ' ')" }
}

function Update-Deployment {
    # Build with the world online, then drain before replacing the storage image.
    Invoke-Compose -ComposeArguments @('config', '--quiet')
    $composeText = & docker compose config --format json
    if ($LASTEXITCODE -ne 0) { throw 'Could not inspect configured world services.' }
    $composeConfig = ($composeText -join "`n") | ConvertFrom-Json
    $worldServices = @($composeConfig.services.PSObject.Properties | Where-Object {
        $arguments = @($_.Value.command)
        $roleIndex = [Array]::IndexOf($arguments, '--role')
        $roleIndex -ge 0 -and $roleIndex + 1 -lt $arguments.Count -and $arguments[$roleIndex + 1] -eq 'zone'
    } | ForEach-Object { $_.Name })
    if ($worldServices.Count -eq 0) { throw 'No world service found; refusing an unsafe deployment.' }
    Invoke-Compose -ComposeArguments @('build')
    Invoke-Compose -ComposeArguments @('stop', 'gateway')
    Invoke-Compose -ComposeArguments (@('stop') + $worldServices)
    Invoke-Compose -ComposeArguments @('stop', 'auth', 'social')
    Invoke-Compose -ComposeArguments @('up', '-d', '--no-build', '--wait')
}

function Get-SourceStamp {
    $files = foreach ($folder in @('src', 'include', 'tests', 'config', 'data')) {
        Get-ChildItem -LiteralPath (Join-Path $sourceRoot $folder) -File -Recurse
    }
    $files += Get-Item -LiteralPath @(
        (Join-Path $sourceRoot 'CMakeLists.txt'),
        (Join-Path $sourceRoot 'Dockerfile'),
        (Join-Path $sourceRoot 'compose.yaml')
    )
    return ($files | Sort-Object FullName | ForEach-Object {
        "$($_.FullName)|$($_.Length)|$($_.LastWriteTimeUtc.Ticks)"
    }) -join "`n"
}

Push-Location $sourceRoot
try {
    $builtStamp = Get-SourceStamp
    Update-Deployment
    if ($Watch) {
        Write-Host 'Watching sources and data; deployments drain the world before replacing services.'
        while ($true) {
            Start-Sleep -Seconds 1
            if ((Get-SourceStamp) -ne $builtStamp) {
                Start-Sleep -Milliseconds 500
                # Keep the pre-build stamp so edits made during compilation trigger another deploy.
                $builtStamp = Get-SourceStamp
                Update-Deployment
            }
        }
    }
} finally {
    Pop-Location
}
