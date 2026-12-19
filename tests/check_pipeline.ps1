# Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "..\tools\check_pipeline.ps1")

$RepoRoot = Join-Path ([IO.Path]::GetTempPath()) ("ModernCore-pipeline-" + [guid]::NewGuid().ToString("N"))
$BaselinePath = Join-Path $RepoRoot "build\bench_baseline.json"
$AnalyzeLog = Join-Path $RepoRoot "build\static_analysis.log"
$Result = Join-Path $RepoRoot "build\tests\mc_bench_last.txt"
$AnalysisSources = Join-Path $RepoRoot "build\analysis_sources.rsp"
$SourceRoot = Join-Path $RepoRoot "src"
$NestedSourceDir = Join-Path $SourceRoot "feature\nested with spaces"
$MainUnit = Join-Path $SourceRoot "main.cpp"
$NestedUnit = Join-Path $NestedSourceDir "extra 100%.cpp"
$DuplicateUnit = Join-Path $NestedSourceDir "MAIN.cpp"
$Fixture = @'
(A) Naive Immediate 2500 draws+Map   : CPU avg=1 GPU=1 max 100 FPS
(B) ReplayCL ExecuteCommandList(2500): CPU avg=1 GPU=1 max 100 FPS
(C) Retained Mega-Draw (16 buckets)  : CPU avg=1 GPU=1 max 100 FPS
MSAA 1x test: GPU = 1 ms/f (100 FPS)
MSAA 4x test: GPU = 1 ms/f (100 FPS)
MSAA 8x test: GPU = 1 ms/f (100 FPS)
Arizona 640x540 [6-StagingRing] | CPU avg=1 GPU=1
Amazing 1920x1080 [6-StagingRing] | CPU avg=1 GPU=1
2.05M Ray-Tri LOS: Scalar=2 ms test SSE2-4wide=1.00 ms
'@

function Run-InVs32([string]$Commands) {
    if ($Commands.Contains("mc_bench.exe")) {
        if ($null -ne $script:Sample) { Set-Content -LiteralPath $Result -Value $script:Sample }
    } elseif ($script:WriteAnalysis) {
        $script:AnalysisCommand = $Commands
        Set-Content -LiteralPath $AnalyzeLog -Value "unit.cpp"
    }
    return $script:ToolExit
}

function Assert-Gate([string]$Name, [bool]$ShouldPass, [scriptblock]$Action) {
    $passed = $true
    try { & $Action *> $null } catch { $passed = $false }
    if ($passed -ne $ShouldPass) { $script:Failures += $Name }
}

$Failures = @()
$ToolExit = 0
$Sample = $Fixture
$WriteAnalysis = $true
$null = New-Item -Path (Split-Path $Result) -ItemType Directory
try {
    Assert-Gate "missing baseline" $false { Gate-Bench $false }
    if (Test-Path -LiteralPath $BaselinePath) { $Failures += "compare created a baseline" }
    if (Test-Path -LiteralPath $Result) { $Failures += "missing baseline launched the benchmark" }
    Assert-Gate "baseline" $true { Gate-Bench $true }
    $original = Get-Content -LiteralPath $BaselinePath -Raw
    Assert-Gate "stable" $true { Gate-Bench $false }
    $Sample = $Fixture.Replace("max 100 FPS", "max 85 FPS").Replace("1.00 ms", "1.25 ms")
    Assert-Gate "exact threshold" $true { Gate-Bench $false }
    $Sample = $Fixture.Replace("max 100 FPS", "max 84 FPS")
    Assert-Gate "FPS regression" $false { Gate-Bench $false }
    $Sample = $Fixture.Replace("1.00 ms", "1.26 ms")
    Assert-Gate "latency regression" $false { Gate-Bench $false }
    $Sample = $Fixture.Replace("1.00 ms", "0.02 ms")
    Assert-Gate "small baseline" $true { Gate-Bench $true }
    $Sample = $Fixture.Replace("1.00 ms", "0.025 ms")
    Assert-Gate "small exact threshold" $true { Gate-Bench $false }
    $Sample = $Fixture.Replace("1.00 ms", "0.026 ms")
    Assert-Gate "small latency regression" $false { Gate-Bench $false }
    Set-Content -LiteralPath $BaselinePath -Value $original -NoNewline -Encoding UTF8
    $Sample = $null
    Assert-Gate "stale result" $false { Gate-Bench $false }
    $Sample = $Fixture.Replace("MSAA 8x", "missing")
    Assert-Gate "partial result" $false { Gate-Bench $false }
    Assert-Gate "incomplete baseline update" $false { Gate-Bench $true }
    if ((Get-Content -LiteralPath $BaselinePath -Raw) -ne $original) { $Failures += "baseline overwritten" }
    $Sample = $Fixture
    Set-Content -LiteralPath $BaselinePath -Value '{"immediate_fps":'
    Assert-Gate "malformed baseline" $false { Gate-Bench $false }
    Set-Content -LiteralPath $BaselinePath -Value '{"immediate_fps": 100}'
    Assert-Gate "incomplete baseline" $false { Gate-Bench $false }
    Assert-Gate "analysis without sources" $false { Gate-Analyze }
    $null = New-Item -Path $NestedSourceDir -ItemType Directory -Force
    Set-Content -LiteralPath $MainUnit -Value "int root;"
    Set-Content -LiteralPath $NestedUnit -Value "int nested;"
    Assert-Gate "valid analysis" $true { Gate-Analyze }
    if ($AnalysisCommand -notmatch '@"build\\analysis_sources\.rsp"') { $Failures += "analysis did not use the compiler response file" }
    if (-not (Test-Path -LiteralPath $AnalysisSources)) {
        $Failures += "analysis did not record the source list"
    } else {
        $sources = @(Get-Content -LiteralPath $AnalysisSources)
        if ($sources.Count -ne 2 -or '"src\main.cpp"' -notin $sources -or '"src\feature\nested with spaces\extra 100%.cpp"' -notin $sources) {
            $Failures += "analysis did not enumerate exactly the two translation units"
        }
    }
    Set-Content -LiteralPath $DuplicateUnit -Value "int duplicate;"
    Assert-Gate "duplicate object names" $false { Gate-Analyze }
    Remove-Item -LiteralPath $DuplicateUnit
    $ToolExit = 9
    Assert-Gate "failed analysis" $false { Gate-Analyze }
    $ToolExit = 0
    $WriteAnalysis = $false
    Assert-Gate "stale analysis" $false { Gate-Analyze }
} finally {
    foreach ($path in @($Result, $AnalyzeLog, $BaselinePath, $AnalysisSources, $DuplicateUnit, $MainUnit, $NestedUnit, $NestedSourceDir, (Split-Path $NestedSourceDir), $SourceRoot, (Split-Path $Result), (Split-Path $BaselinePath), $RepoRoot)) {
        if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path -Force }
    }
}
if ($Failures.Count) { throw ("Pipeline accepted invalid results or rejected valid ones: " + ($Failures -join ", ")) }
Write-Host "check_pipeline: threshold, missing data, stale files and tool errors PASS"
