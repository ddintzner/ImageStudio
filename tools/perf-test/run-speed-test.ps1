# SPDX-License-Identifier: GPL-3.0-or-later
#
# Runs the ImageStudio speed test on Windows against an unpacked build.
#
#   pwsh tools/perf-test/run-speed-test.ps1 -AppDir <folder with bin\imagestudio.exe> -OutDir <folder>
#
# It installs the test as a Python plugin into this user's ImageStudio
# profile, starts the app, waits for it to quit (or kills it after
# -TimeoutMinutes) and then runs compare.py. Exit code 1 = test failed.
# Do not run it with a profile you care about: it enables the plugin there.

param(
    [Parameter(Mandatory = $true)][string]$AppDir,
    [Parameter(Mandatory = $true)][string]$OutDir,
    [int]$TimeoutMinutes = 25,
    [int]$Repeat = 4
)

$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$OutDir = (Resolve-Path $OutDir).Path

$exe = Get-ChildItem -Path $AppDir -Recurse -Filter imagestudio.exe | Select-Object -First 1
if (-not $exe) { throw "imagestudio.exe not found under $AppDir" }
Write-Host "App: $($exe.FullName)"

# Python plugin into the per-user data folder (%APPDATA%\ImageStudio\krita\pykrita)
$pykrita = Join-Path $env:APPDATA 'ImageStudio\krita\pykrita'
New-Item -ItemType Directory -Force -Path $pykrita | Out-Null
Copy-Item -Force (Join-Path $here 'imagestudio_perftest.desktop') $pykrita
Copy-Item -Force -Recurse (Join-Path $here 'imagestudio_perftest') $pykrita

# Enable it in the main config (%LOCALAPPDATA%\imagestudiorc)
$rc = Join-Path $env:LOCALAPPDATA 'imagestudiorc'
$lines = @()
if (Test-Path $rc) { $lines = Get-Content $rc | Where-Object { $_ -notmatch '^enable_imagestudio_perftest=' } }
if (-not ($lines -contains '[python]')) { $lines += ''; $lines += '[python]' }
$out = @()
foreach ($l in $lines) {
    $out += $l
    if ($l -eq '[python]') { $out += 'enable_imagestudio_perftest=true' }
}
Set-Content -Path $rc -Value $out -Encoding utf8

$results = Join-Path $OutDir 'results.json'
$waitLog = Join-Path $OutDir 'blocking-waits.jsonl'
Remove-Item -Force -ErrorAction SilentlyContinue $results, $waitLog
$env:IMAGESTUDIO_PERFTEST_OUT = $results
$env:IMAGESTUDIO_PERF_LOG = $waitLog
$env:IMAGESTUDIO_PERFTEST_WORKDIR = $OutDir
$env:IMAGESTUDIO_PERFTEST_REPEAT = "$Repeat"

$stdout = Join-Path $OutDir 'app-stdout.log'
$stderr = Join-Path $OutDir 'app-stderr.log'
$sw = [Diagnostics.Stopwatch]::StartNew()
$proc = Start-Process -FilePath $exe.FullName -PassThru `
    -RedirectStandardOutput $stdout -RedirectStandardError $stderr
if (-not $proc.WaitForExit($TimeoutMinutes * 60 * 1000)) {
    Write-Host "::error::ImageStudio did not finish the speed test in $TimeoutMinutes minutes; killing it."
    Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
}
Write-Host "App ran for $([int]$sw.Elapsed.TotalSeconds) s, exit code $($proc.ExitCode)"
Get-Content $stdout -ErrorAction SilentlyContinue | Select-String 'perftest' | ForEach-Object { Write-Host $_ }

# Keep the test document out of the uploaded results
Remove-Item -Force -ErrorAction SilentlyContinue (Join-Path $OutDir 'speed-test-document.kra')

$summary = $env:GITHUB_STEP_SUMMARY
$compareArgs = @((Join-Path $here 'compare.py'), $results, '--new-baselines', (Join-Path $OutDir 'new-baselines.json'))
if ($summary) { $compareArgs += @('--summary', $summary) }
python @compareArgs
exit $LASTEXITCODE
