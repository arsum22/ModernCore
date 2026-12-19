# Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
param(
    [Parameter(Mandatory = $true)][string]$RepoRoot,
    [Parameter(Mandatory = $true)][string]$OutputPath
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
