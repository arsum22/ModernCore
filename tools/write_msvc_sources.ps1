# Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
param(
    [Parameter(Mandatory = $true)][string]$RepoRoot,
    [Parameter(Mandatory = $true)][string]$OutputPath,
    [string]$BuildInfoPath
)

$ErrorActionPreference = "Stop"
$src = (Resolve-Path -LiteralPath (Join-Path $RepoRoot "src")).Path
$units = @(Get-ChildItem -LiteralPath $src -Recurse -File -Filter "*.cpp" | Sort-Object FullName)
if ($units.Count -eq 0) { throw "No C++ sources found under src\." }

# MSVC writes objects by basename when /Fo names a shared directory.
$duplicates = $units | Group-Object BaseName | Where-Object Count -gt 1
if ($duplicates) {
    $duplicateNames = ($duplicates | ForEach-Object Name) -join ", "
    throw "C++ sources would share MSVC object filenames: $duplicateNames"
}

$paths = $units | ForEach-Object { '"src\' + $_.FullName.Substring($src.Length + 1) + '"' }
Set-Content -LiteralPath $OutputPath -Value $paths -Encoding Unicode

if ($BuildInfoPath) {
    $commit = "unknown"
    $state = "unknown"
    $channel = "local"
    $version = "unknown"
    # Archives must never inherit an unrelated parent repository's identity.
    if ((Test-Path -LiteralPath (Join-Path $RepoRoot ".git")) -and (Get-Command git -ErrorAction SilentlyContinue)) {
        $head = git -C $RepoRoot rev-parse --verify HEAD
        if ($LASTEXITCODE -eq 0 -and $head -cmatch '^[0-9a-f]{40}$') {
            $commit = $head
            $changes = git -C $RepoRoot status --porcelain --untracked-files=normal -- src tools build.bat
            if ($LASTEXITCODE -eq 0) {
                $state = if ($changes) { "modified" } else { "clean" }
            }
            # Release identity: an exact tag on HEAD yields "v1.2", a tagged ancestor yields
            # "v1.2-4-gabc1234", and a repo without reachable tags falls back to the short hash.
            $describe = git -C $RepoRoot describe --tags --always --dirty 2>$null
            if ($LASTEXITCODE -eq 0 -and $describe -cmatch '\A[A-Za-z0-9][A-Za-z0-9._+-]{0,95}\z') {
                $version = ("$describe").Trim()
            }
        }
    }
    if ($env:GITHUB_ACTIONS -eq "true" -and $env:GITHUB_SHA -eq $commit -and $state -eq "clean") {
        $channel = "ci"
        if ($env:MC_RELEASE_VERSION) {
            if ($env:MC_RELEASE_VERSION -cnotmatch '\Av[0-9][A-Za-z0-9._+-]{0,78}\z') { throw "Invalid release version" }
            $version = $env:MC_RELEASE_VERSION
        }
    }
    Set-Content -LiteralPath $BuildInfoPath -Encoding Ascii -Value @(
        "#define MC_BUILD_VERSION ""$version"""
        "#define MC_BUILD_COMMIT ""$commit"""
        "#define MC_BUILD_STATE ""$state"""
        "#define MC_BUILD_CHANNEL ""$channel"""
    )
}
