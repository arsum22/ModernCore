# Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
# Local ModernCore verification, regression test & FPS benchmark pipeline.
param(
    [string]$Mode = "full"
)

$ErrorActionPreference = "Stop"
$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
Set-Location $RepoRoot

$BaselinePath = Join-Path $RepoRoot "build\bench_baseline.json"
$AnalyzeLog   = Join-Path $RepoRoot "build\static_analysis.log"
$LocLimit     = 1500

function Find-VsDir {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vswhere) {
        $d = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
        if ($d -and (Test-Path "$d\VC\Auxiliary\Build\vcvars32.bat")) { return $d }
    }
    foreach ($cand in @(
        "C:\Program Files\Microsoft Visual Studio\2022\Enterprise",
        "C:\Program Files\Microsoft Visual Studio\2022\Professional",
        "C:\Program Files\Microsoft Visual Studio\2022\Community",
        "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools"
    )) {
        if (Test-Path "$cand\VC\Auxiliary\Build\vcvars32.bat") { return $cand }
    }
    throw "Visual Studio 2022 C++ x86 tools not found."
}

function Run-InVs32([string]$BatBody) {
    $vsDir = Find-VsDir
    $tmp = Join-Path $env:TEMP ("mc_pipe_" + [guid]::NewGuid().ToString("N") + ".cmd")
    $content = "@echo off`r`ncall `"$vsDir\VC\Auxiliary\Build\vcvars32.bat`" >nul || exit /b 1`r`ncd /d `"$RepoRoot`"`r`n$BatBody`r`n"
    Set-Content -Path $tmp -Value $content -Encoding ASCII
    try {
        & cmd.exe /c $tmp | Out-Host
        return $LASTEXITCODE
    } finally {
        Remove-Item -Force -ErrorAction SilentlyContinue $tmp
    }
}

function Step-Banner([string]$Title) {
    Write-Host ""
    Write-Host "======================================================================" -ForegroundColor Cyan
    Write-Host "  $Title" -ForegroundColor Cyan
    Write-Host "======================================================================" -ForegroundColor Cyan
}

function Gate-Loc {
    Step-Banner "[GATE 1] HYGIENE & FILE SIZE LIMIT (<= $LocLimit LOC)"
    $files = Get-ChildItem -Path "src" -Recurse -File
    $over = @()
    $maxLoc = 0
    $maxFile = ""
    foreach ($f in $files) {
        $n = (Get-Content -Path $f.FullName).Count
        if ($n -gt $maxLoc) { $maxLoc = $n; $maxFile = $f.FullName.Substring($RepoRoot.Length + 1) }
        if ($n -gt $LocLimit) {
            $over += "$($f.FullName.Substring($RepoRoot.Length + 1)): $n lines (limit $LocLimit)"
        }
    }
    if ($over.Count -gt 0) {
        $over | ForEach-Object { Write-Host "  [FAIL] $_" -ForegroundColor Red }
        exit 1
    }
    Write-Host "  [PASS] $($files.Count) files in src/ OK (largest: $maxFile = $maxLoc LOC)" -ForegroundColor Green
}

function Gate-Build {
    Step-Banner "[GATE 2] FULL RELEASE BUILD (build.bat, MSVC x86 /W4 /WX)"
    $sw = [Diagnostics.Stopwatch]::StartNew()
    $rc = Run-InVs32 "call build.bat || exit /b 1"
    $sw.Stop()
    if ($rc -ne 0) {
        Write-Host "  [FAIL] build.bat exited with code $rc" -ForegroundColor Red
        exit $rc
    }
    $asi = Join-Path $RepoRoot "build\ModernCore(tg @softik_inquisitor).asi"
    $sha = (Get-FileHash $asi -Algorithm SHA256).Hash.ToLowerInvariant().Substring(0, 16)
    $kb  = [Math]::Round((Get-Item $asi).Length / 1024.0, 1)
    Write-Host ("  [PASS] Build green in {0:N1}s | {1} KB | sha256={2}..." -f $sw.Elapsed.TotalSeconds, $kb, $sha) -ForegroundColor Green
}

function Gate-Tests {
    Step-Banner "[GATE 3] REGRESSION & GPU TEST SUITE (tests\*.cpp)"
    $tests = Get-ChildItem -Path "tests\*.cpp" | Sort-Object Name
    if ($tests.Count -eq 0) {
        Write-Host "  [WARN] No tests found in tests\" -ForegroundColor Yellow
        return
    }
    $lines = @("if not exist build\tests mkdir build\tests")
    foreach ($t in $tests) {
        $name = $t.BaseName
        $lines += "echo   [TEST] Building $name..."
        $lines += "cl /nologo /std:c++20 /EHsc /O2 /W4 /WX /utf-8 /DNOMINMAX /Isrc `"tests\$($t.Name)`" /Fo:build\tests\ /Fe:`"build\tests\$name.exe`" || exit /b 1"
        $lines += "`"build\tests\$name.exe`" || exit /b 1"
    }
    $sw = [Diagnostics.Stopwatch]::StartNew()
    $rc = Run-InVs32 ($lines -join "`r`n")
    $sw.Stop()
    if ($rc -ne 0) {
        Write-Host "  [FAIL] Regression test suite failed (exit=$rc)" -ForegroundColor Red
        exit $rc
    }
    Write-Host ("  [PASS] All {0} test suites PASSED in {1:N1}s" -f $tests.Count, $sw.Elapsed.TotalSeconds) -ForegroundColor Green
}

function Parse-BenchMetrics([string]$Text) {
    $m = [ordered]@{}
    if ($Text -match '\(A\) Naive Immediate 2500 draws\+Map\s*:\s*CPU avg=([0-9.]+).*?GPU=([0-9.]+).*?max ([0-9.]+) FPS') {
        $m.immediate_cpu_ms = [double]$Matches[1]
        $m.immediate_gpu_ms = [double]$Matches[2]
        $m.immediate_fps    = [double]$Matches[3]
    }
    if ($Text -match '\(B\) ReplayCL ExecuteCommandList\(2500\):\s*CPU avg=([0-9.]+).*?GPU=([0-9.]+).*?max ([0-9.]+) FPS') {
        $m.replay_cl_cpu_ms = [double]$Matches[1]
        $m.replay_cl_gpu_ms = [double]$Matches[2]
        $m.replay_cl_fps    = [double]$Matches[3]
    }
    if ($Text -match '\(C\) Retained Mega-Draw \(16 buckets\)\s*:\s*CPU avg=([0-9.]+).*?GPU=([0-9.]+).*?max ([0-9.]+) FPS') {
        $m.mega_draw_cpu_ms = [double]$Matches[1]
        $m.mega_draw_gpu_ms = [double]$Matches[2]
        $m.mega_draw_fps    = [double]$Matches[3]
    }
    if ($Text -match 'MSAA 1x .*?GPU = ([0-9.]+) ms/f \(([0-9.]+) FPS') {
        $m.msaa1x_gpu_ms = [double]$Matches[1]; $m.msaa1x_fps = [double]$Matches[2]
    }
    if ($Text -match 'MSAA 4x .*?GPU = ([0-9.]+) ms/f \(([0-9.]+) FPS') {
        $m.msaa4x_gpu_ms = [double]$Matches[1]; $m.msaa4x_fps = [double]$Matches[2]
    }
    if ($Text -match 'MSAA 8x .*?GPU = ([0-9.]+) ms/f \(([0-9.]+) FPS') {
        $m.msaa8x_gpu_ms = [double]$Matches[1]; $m.msaa8x_fps = [double]$Matches[2]
    }
    if ($Text -match 'Arizona 640x540\s+\[6-StagingRing\]\s*\|\s*CPU avg=([0-9.]+).*?GPU=([0-9.]+)') {
        $m.cef_arz_cpu_ms = [double]$Matches[1]; $m.cef_arz_gpu_ms = [double]$Matches[2]
    }
    if ($Text -match 'Amazing 1920x1080 \[6-StagingRing\]\s*\|\s*CPU avg=([0-9.]+).*?GPU=([0-9.]+)') {
        $m.cef_amz_cpu_ms = [double]$Matches[1]; $m.cef_amz_gpu_ms = [double]$Matches[2]
    }
    if ($Text -match '2\.05M Ray-Tri LOS: Scalar=([0-9.]+) ms .*?SSE2-4wide=([0-9.]+) ms') {
        $m.los_scalar_ms = [double]$Matches[1]; $m.los_sse2_ms = [double]$Matches[2]
    }
    return $m
}

function Gate-Bench([bool]$SaveBaseline) {
    Step-Banner "[GATE 4] HARDWARE GPU/CPU FPS BENCHMARK (tools\mc_bench.cpp)"
    $outFile = Join-Path $RepoRoot "build\tests\mc_bench_last.txt"
    $bat = @"
if not exist build\tests mkdir build\tests
cl /nologo /std:c++20 /EHsc /O2 /arch:SSE2 /W4 /WX /utf-8 /DNOMINMAX tools\mc_bench.cpp /Fo:build\tests\ /Fe:build\tests\mc_bench.exe d3d11.lib dxgi.lib d3dcompiler.lib winmm.lib || exit /b 1
build\tests\mc_bench.exe > "$outFile"
exit /b %ERRORLEVEL%
"@
    if (Test-Path -LiteralPath $outFile) { Remove-Item -LiteralPath $outFile -Force }
    $rc = Run-InVs32 $bat
    if (Test-Path $outFile) {
        $txt = Get-Content -Path $outFile -Raw
        Write-Host $txt
    } else {
        $txt = ""
    }
    if ($rc -ne 0) {
        Write-Host "  [FAIL] mc_bench.exe failed (exit=$rc)" -ForegroundColor Red
        exit $rc
    }

    $cur = Parse-BenchMetrics $txt
    $fpsKeys = @("immediate_fps", "replay_cl_fps", "mega_draw_fps", "msaa1x_fps", "msaa4x_fps", "msaa8x_fps")
    $msKeys = @("cef_arz_gpu_ms", "cef_amz_gpu_ms", "los_sse2_ms")
    foreach ($k in ($fpsKeys + $msKeys)) {
        if (-not $cur.Contains($k) -or [double]$cur[$k] -le 0) {
            throw "Missing or invalid benchmark metric '$k'. Baseline left unchanged."
        }
    }
    if ($SaveBaseline -or -not (Test-Path $BaselinePath)) {
        $cur | ConvertTo-Json -Depth 4 | Set-Content -Path $BaselinePath -Encoding UTF8
        Write-Host "  [BASELINE] Saved local FPS baseline -> build\bench_baseline.json" -ForegroundColor Yellow
        return
    }

    $base = Get-Content -Path $BaselinePath -Raw | ConvertFrom-Json
    foreach ($k in ($fpsKeys + $msKeys)) {
        $value = [double]$base.$k
        if ($value -le 0 -or [double]::IsNaN($value) -or [double]::IsInfinity($value)) {
            throw "Missing or invalid baseline metric '$k'. Review the local baseline."
        }
    }
    Write-Host ""
    Write-Host "  --- BASELINE DIFF (vs build\bench_baseline.json) ---" -ForegroundColor Cyan
    $regressions = 0
    foreach ($k in ($fpsKeys + $msKeys)) {
        # Compare decimal measurements directly so exact boundaries cannot round into failures.
        $c = [decimal]$cur[$k]
        $b = [decimal]$base.$k
        $pct = (($c - $b) / $b) * 100
        if ($k -in $fpsKeys) {
            $regressed = $c * 100 -lt $b * 85
            $faster = $pct -gt 5
            $fmt = "  {0} {1,-16}: {2,7:N0} FPS  (base {3,7:N0}, {4:+0.0;-0.0;0.0}%)"
        } else {
            $regressed = $c * 100 -gt $b * 125
            $faster = $pct -lt -5
            $fmt = "  {0} {1,-16}: {2,7:N3} ms   (base {3,7:N3}, {4:+0.0;-0.0;0.0}%)"
        }
        $tag = if ($regressed) { $regressions++; "[REGR]" } elseif ($faster) { "[FAST]" } else { "[ OK ]" }
        $clr = if ($regressed) { "Red" } elseif ($faster) { "Green" } else { "Gray" }
        Write-Host ($fmt -f $tag, $k, $c, $b, $pct) -ForegroundColor $clr
    }
    if ($regressions -gt 0) {
        throw "Detected $regressions performance regression(s) vs baseline."
    } else {
        Write-Host "  [PASS] Zero performance regressions vs baseline." -ForegroundColor Green
    }
}

function Gate-Analyze {
    Step-Banner "[STATIC ANALYSIS] MSVC /analyze AUDIT ACROSS src/"

    # Derive the translation units from the tree instead of a hand-kept directory list: the old list
    # (main.cpp + core/input/sim/gfx/retained/ui) had to be edited by hand whenever src\ gained a
    # subdirectory, and until someone noticed, Gate-Loc counted those files while /analyze skipped them.
    # Resolve src\ from the tree we are actually sitting in and keep the emitted paths relative, the
    # same shape the hand-written list used - tests\check_pipeline.ps1 dot-sources this script with a
    # redirected $RepoRoot, so nothing here may depend on that variable.
    $srcRoot = (Resolve-Path -LiteralPath "src").Path
    $srcFiles = @(Get-ChildItem -LiteralPath $srcRoot -Recurse -File -Filter "*.cpp" |
        Sort-Object FullName |
        ForEach-Object { "src\" + $_.FullName.Substring($srcRoot.Length + 1) })
    if ($srcFiles.Count -eq 0) { throw "No C++ sources found under src\; nothing to analyze." }

    $clFlags = (@(
        '/nologo', '/MP', '/c', '/O2', '/arch:SSE2', '/MT', '/GR-', '/EHs-c-', '/W4',
        '/analyze:only', '/analyze:external-', '/external:anglebrackets', '/external:W0',
        '/std:c++20', '/utf-8', '/DNDEBUG', '/DNOMINMAX', '/DMC_HAS_PRECOMPILED_SHADERS',
        '/Isrc', '/Ibuild', '/Fo"build\analyze_obj\\"'
    ) -join ' ')

    $batLines = @(
        'if not exist build\analyze_obj mkdir build\analyze_obj',
        'if not exist build\precompiled_shaders.h (',
        '    cl /nologo /O2 /MT /EHsc /std:c++20 /utf-8 tools\gen_shaders.cpp /Fo:build\ /Fe:build\gen_shaders.exe d3dcompiler.lib >nul || exit /b 1',
        '    build\gen_shaders.exe build\precompiled_shaders.h || exit /b 1',
        ')'
    )
    # cmd caps a command line at 8191 characters, so hand cl the sources in chunks; the first chunk
    # creates the report, the rest append to it.
    $chunks = @()
    $cur = @()
    $len = 0
    foreach ($f in $srcFiles) {
        $quoted = '"' + $f + '"'
        if ($cur.Count -gt 0 -and ($len + $quoted.Length + 1) -gt 4000) {
            $chunks += ,$cur
            $cur = @()
            $len = 0
        }
        $cur += $quoted
        $len += $quoted.Length + 1
    }
    if ($cur.Count -gt 0) { $chunks += ,$cur }
    for ($i = 0; $i -lt $chunks.Count; ++$i) {
        $redirect = if ($i -eq 0) { '> ' } else { '>> ' }
        $batLines += ('cl ' + $clFlags + ' ' + ($chunks[$i] -join ' ') + ' ' + $redirect + '"' + $AnalyzeLog + '" 2>&1 || exit /b 1')
    }
    $batLines += 'exit /b 0'
    $bat = $batLines -join "`r`n"
    if (Test-Path -LiteralPath $AnalyzeLog) { Remove-Item -LiteralPath $AnalyzeLog -Force }
    $sw = [Diagnostics.Stopwatch]::StartNew()
    $rc = Run-InVs32 $bat
    $sw.Stop()
    if ($rc -ne 0) { throw "MSVC /analyze failed (exit=$rc). See $AnalyzeLog" }
    if (-not (Test-Path -LiteralPath $AnalyzeLog) -or (Get-Item -LiteralPath $AnalyzeLog).Length -eq 0) {
        throw "MSVC /analyze produced no report."
    }
    $lines = Get-Content -LiteralPath $AnalyzeLog
    $warns = $lines | Where-Object { $_ -match 'warning C\d+:' }
    Write-Host ("  Completed /analyze in {0:N1}s (exit={1}) | Total analyzer warnings: {2}" -f $sw.Elapsed.TotalSeconds, $rc, $warns.Count) -ForegroundColor Cyan
    if ($warns.Count -gt 0) {
        Write-Host "  Top warning codes:" -ForegroundColor Yellow
        $warns | ForEach-Object { if ($_ -match 'warning (C\d+):') { $Matches[1] } } |
            Group-Object | Sort-Object Count -Descending | Select-Object -First 12 |
            ForEach-Object { Write-Host ("    {0}: {1} occurrences" -f $_.Name, $_.Count) }
        Write-Host "  Full log saved to: build\static_analysis.log" -ForegroundColor Gray
    }
}

if ($MyInvocation.InvocationName -eq ".") { return }

switch ($Mode.ToLowerInvariant()) {
    "fast" {
        Gate-Loc; Gate-Build; Gate-Tests
    }
    "bench" {
        Gate-Bench $false
    }
    "save-baseline" {
        Gate-Loc; Gate-Build; Gate-Tests; Gate-Bench $true
    }
    "analyze" {
        Gate-Analyze
    }
    default {
        Gate-Loc; Gate-Build; Gate-Tests; Gate-Bench $false
    }
}

Write-Host ""
Write-Host "PIPELINE COMPLETE ($Mode)." -ForegroundColor Green
