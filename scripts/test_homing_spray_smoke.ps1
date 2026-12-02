# Live-game smoke: 부채꼴 산개탄 (SYN_V_SPRAY) + 추적 유도탄 (SYN_V_HOMING).
# A spread volley of aimed homing shots must not fold into one line
# (Docs/Plans/2026-12-01_유도탄_커서표적.md, 후속 2026-12-02).
# Scene 1 (one enemy at the cursor): screenshots mid-flight show the three shots apart.
# Scene 2 (three enemies round the cursor): each shot takes a different enemy -> all three are hit.
# Needs Asteria.exe in ASTERIA_TEST_EXE_DIR (default build\windows\x64\Release).
# Uses a throwaway save folder; the run is silent and opens on desktop 2.
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$exeDir = if ($env:ASTERIA_TEST_EXE_DIR) { $env:ASTERIA_TEST_EXE_DIR } else { Join-Path $root 'build\windows\x64\Release' }
$exe = Join-Path $exeDir 'Asteria.exe'
if (-not (Test-Path $exe)) { throw "build first: $exe" }
$shots = Join-Path $exeDir 'Screenshots'
Remove-Item (Join-Path $shots 'homingspray_*') -ErrorAction SilentlyContinue
Remove-Item (Join-Path $shots 'homing_state.txt') -ErrorAction SilentlyContinue
$saveDir = Join-Path $env:TEMP "asteria-homingspray-smoke-$PID"
New-Item -ItemType Directory -Force $saveDir | Out-Null
$hp = 1000000
$steps = @('RUN~0.3', 'NOSPAWN=1~0.02', 'GOD=1~0.02', 'MOBCLEAR~0.05',
    'GIVE=SYN_V_HOMING~0.02', 'GIVE=SYN_V_SPRAY~0.05',
    # scene 1: one enemy at the aimed spot
    'SPAWN=0~0.05', 'MOBAT=0,600,0~0.02', "MOBHP=$hp~0.1",
    'AIMAT=600,0~0.02', 'FIRE=1~0.12', 'S_one_a~0.08', 'S_one_b~0.08', 'S_one_c~0.4', 'FIRE=0~0.6',
    # scene 2: three enemies round the aimed spot (fresh pins)
    'MOBCLEAR~0.1', 'PINCLEAR~0.02',
    'SPAWN=0~0.05', 'SPAWN=0~0.05', 'SPAWN=0~0.05',
    'MOBAT=0,560,-170~0.02', 'MOBAT=1,600,0~0.02', 'MOBAT=2,560,170~0.02',
    "MOBHP=$hp~0.1", 'HOMINGDUMP=before~0.02',
    'FIRE=1~0.15', 'S_three~0.6', 'FIRE=0~0.6',
    'HOMINGDUMP=after~0.02')
$env:ASTERIA_SMOKE = $steps -join ';'
$env:ASTERIA_SMOKE_TAG = 'homingspray'
$env:ASTERIA_SMOKE_SIZE = '1280x720'
$env:ASTERIA_SAVE_DIR = $saveDir
try {
    $p = Start-Process -FilePath $exe -WorkingDirectory $exeDir -PassThru -WindowStyle Hidden
    if (-not $p.WaitForExit(120000)) { $p.Kill(); throw 'homing spray smoke timed out' }
    if ($p.ExitCode -ne 0) { throw "homing spray smoke exited with $($p.ExitCode)" }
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
"damage taken: top(0)=$($after[0]) mid(1)=$($after[1]) bottom(2)=$($after[2])"
foreach ($i in 0..2) { if (-not ($after[$i] -gt 0)) { throw "FAIL: enemy $i near the cursor took no damage" } }
'PASS'
