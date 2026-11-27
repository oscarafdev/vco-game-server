param(
    [ValidateSet('Debug','Release')][string]$Configuration='Release',
    [switch]$WithBboResources
)
$ErrorActionPreference='Stop'
$sourceRoot = Split-Path $PSScriptRoot -Parent
$workspaceRoot = Split-Path $sourceRoot -Parent
$resourceRoot = Join-Path $workspaceRoot 'Client/voyage/resource'
if ($env:VCO_RESOURCE_PATH) {
    $resourceRoot = [IO.Path]::GetFullPath($env:VCO_RESOURCE_PATH)
}
$resourceArguments = @('--mount', "type=bind,source=$resourceRoot,target=/client/resource,readonly",
                       '-e', 'VCO_RESOURCE_PATH=/client/resource')
if ($WithBboResources) {
    $bboResourceRoot = Join-Path $workspaceRoot 'Bounty Bay Online(ENG)/voyage/RESOURCE'
    if ($env:VCO_BBO_RESOURCE_PATH) {
        $bboResourceRoot = [IO.Path]::GetFullPath($env:VCO_BBO_RESOURCE_PATH)
    }
    if (-not (Test-Path -LiteralPath $bboResourceRoot -PathType Container)) {
        throw 'BBO RESOURCE directory not found. Set VCO_BBO_RESOURCE_PATH to its installed location.'
    }
    $resourceArguments += @('--mount', "type=bind,source=$bboResourceRoot,target=/bbo/resource,readonly",
                            '-e', 'VCO_BBO_RESOURCE_PATH=/bbo/resource')
}
$snapshotBase = [IO.Path]::GetFullPath((Join-Path $workspaceRoot '.itconfig/build-snapshots'))
$snapshot = Join-Path $snapshotBase ([Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $snapshot -Force | Out-Null
foreach ($entry in @('CMakeLists.txt', 'Dockerfile', 'include', 'src', 'tests', 'data', 'config')) {
    Copy-Item -LiteralPath (Join-Path $sourceRoot $entry) -Destination $snapshot -Recurse
}
# A source edited during the previous build can be older than that build's stale
# object file. Fresh snapshot timestamps invalidate Ninja's timestamp cache;
# persistent ccache reuses objects by content, including all header dependencies.
$snapshotTime = [DateTime]::UtcNow
Get-ChildItem -LiteralPath $snapshot -File -Recurse | ForEach-Object { $_.LastWriteTimeUtc = $snapshotTime }
try {
    # A stable source tree prevents mixed object layouts while development continues.
    & docker build --target toolchain -t vconline-cpp-toolchain:local $snapshot
    if ($LASTEXITCODE -ne 0) { throw 'Toolchain build failed.' }
    & docker run --rm --mount "type=bind,source=$snapshot,target=/src,readonly" @resourceArguments --mount type=volume,source=vconline-cpp-build,target=/build --mount type=volume,source=vconline-cpp-ccache,target=/root/.cache/ccache vconline-cpp-toolchain:local sh -c "cmake -S /src -B /build -G Ninja -DCMAKE_BUILD_TYPE=$Configuration -DCMAKE_CXX_COMPILER_LAUNCHER=ccache && cmake --build /build -j 4 && ctest --test-dir /build --output-on-failure"
    if ($LASTEXITCODE -ne 0) { throw 'C++ build or tests failed.' }
} finally {
    $resolvedSnapshot = [IO.Path]::GetFullPath($snapshot)
    $allowedPrefix = $snapshotBase.TrimEnd('\') + '\'
    if (-not $resolvedSnapshot.StartsWith($allowedPrefix, [StringComparison]::OrdinalIgnoreCase)) {
        throw 'Refusing to remove a build snapshot outside the workspace snapshot directory.'
    }
    Remove-Item -LiteralPath $resolvedSnapshot -Recurse -Force
}
