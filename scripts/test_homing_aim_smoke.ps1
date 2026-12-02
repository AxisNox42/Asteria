# Live-game smoke for 추적 유도탄 (SYN_V_HOMING) aimed homing
# (Docs/Plans/2026-12-01_유도탄_커서표적.md): a shot locks the enemy nearest the cursor
# at fire time, not the one beside the ship.
# Scene: mob 0 pinned right beside the player (above), mob 1 off the aim line near the
# cursor, mob 2 far from both. Firing aims at player+(500,0). Pass: mob 1 takes damage,
# mob 0 and mob 2 take none.
# Needs Asteria.exe in ASTERIA_TEST_EXE_DIR (default build\windows\x64\Release).
# Uses a throwaway save folder; the run is silent and opens on desktop 2.
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$exeDir = if ($env:ASTERIA_TEST_EXE_DIR) { $env:ASTERIA_TEST_EXE_DIR } else { Join-Path $root 'build\windows\x64\Release' }
$exe = Join-Path $exeDir 'Asteria.exe'
if (-not (Test-Path $exe)) { throw "build first: $exe" }
$shots = Join-Path $exeDir 'Screenshots'
Remove-Item (Join-Path $shots 'homing_*') -ErrorAction SilentlyContinue
Remove-Item (Join-Path $shots 'homing_state.txt') -ErrorAction SilentlyContinue
$saveDir = Join-Path $env:TEMP "asteria-homing-smoke-$PID"
New-Item -ItemType Directory -Force $saveDir | Out-Null
$hp = 1000000
$steps = @('RUN~0.3', 'NOSPAWN=1~0.02', 'GOD=1~0.02', 'MOBCLEAR~0.05',
    'GIVE=SYN_V_HOMING~0.05',
    'SPAWN=0~0.05', 'SPAWN=0~0.05', 'SPAWN=0~0.05',
    'MOBAT=0,0,-110~0.02', 'MOBAT=1,520,170~0.02', 'MOBAT=2,-600,300~0.02',
    "MOBHP=$hp~0.1", 'HOMINGDUMP=before~0.02',
    'AIMAT=500,0~0.02', 'FIRE=1~0.6', 'S_flight~1.4', 'FIRE=0~0.5',
    'HOMINGDUMP=after~0.02')
$env:ASTERIA_SMOKE = $steps -join ';'
$env:ASTERIA_SMOKE_TAG = 'homing'
$env:ASTERIA_SMOKE_SIZE = '1280x720'
$env:ASTERIA_SAVE_DIR = $saveDir
try {
    $p = Start-Process -FilePath $exe -WorkingDirectory $exeDir -PassThru -WindowStyle Hidden
    if (-not $p.WaitForExit(120000)) { $p.Kill(); throw 'homing smoke timed out' }
    if ($p.ExitCode -ne 0) { throw "homing smoke exited with $($p.ExitCode)" }
} finally {
    Remove-Item Env:ASTERIA_SMOKE, Env:ASTERIA_SMOKE_TAG, Env:ASTERIA_SMOKE_SIZE, Env:ASTERIA_SAVE_DIR -ErrorAction SilentlyContinue
    Remove-Item -Recurse -Force $saveDir -ErrorAction SilentlyContinue
}
$lines = Get-Content (Join-Path $shots 'homing_state.txt')
$lines
$after = @{}
foreach ($l in $lines) {
    if ($l -match '^after mob i=(\d+) .* hp=([\d.]+)') { $after[[int]$Matches[1]] = $hp - [double]$Matches[2] }
}
"damage taken: near-ship(0)=$($after[0]) near-cursor(1)=$($after[1]) far(2)=$($after[2])"
if (-not ($after[1] -gt 0)) { throw 'FAIL: the enemy near the cursor took no damage' }
if ($after[0] -gt 0) { throw 'FAIL: the enemy beside the ship was hit' }
if ($after[2] -gt 0) { throw 'FAIL: the far enemy was hit' }
'PASS'
