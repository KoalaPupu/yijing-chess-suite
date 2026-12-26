param(
    [switch]$Test,
    [switch]$SkipSqlite
)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
Set-Location $root

$zig = Join-Path $root '.tools\zigpkg\ziglang\zig.exe'
if (-not (Test-Path $zig)) {
    $cmd = Get-Command zig -ErrorAction SilentlyContinue
    if ($cmd) { $zig = $cmd.Source }
    else { throw "Zig compiler not found. Expected .tools\zigpkg\ziglang\zig.exe or zig on PATH." }
}

$sqliteDir = Join-Path $root 'third_party\sqlite-amalgamation-3550000'
if (-not (Test-Path (Join-Path $sqliteDir 'sqlite3.c'))) {
    throw "SQLite amalgamation not found at $sqliteDir"
}

$buildDir = Join-Path $root 'build'
$distDir = Join-Path $root 'dist'
New-Item -ItemType Directory -Force -Path $buildDir, $distDir | Out-Null

$sqliteObj = Join-Path $buildDir 'sqlite3.o'
if (-not $SkipSqlite -or -not (Test-Path $sqliteObj)) {
    Write-Host '[1/4] Compiling SQLite amalgamation...'
    & $zig cc --target=x86_64-windows-gnu -O2 -DSQLITE_THREADSAFE=0 -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_DQS=0 -DSQLITE_DEFAULT_MEMSTATUS=0 -I $sqliteDir -c (Join-Path $sqliteDir 'sqlite3.c') -o $sqliteObj
    if ($LASTEXITCODE -ne 0) { throw 'SQLite build failed' }
}

Write-Host '[2/4] Compiling Windows resources...'
$res = Join-Path $buildDir 'app.res'
& $zig rc /I (Join-Path $root 'src') /fo $res (Join-Path $root 'src\app.rc')
if ($LASTEXITCODE -ne 0) { throw 'Resource build failed' }

$coreSources = @(
    'src\core\game.cpp',
    'src\core\go_engine.cpp',
    'src\core\gomoku_engine.cpp',
    'src\core\xiangqi_engine.cpp',
    'src\core\chess_engine.cpp',
    'src\core\junqi_engine.cpp',
    'src\core\database.cpp'
)
$uiSources = @(
    'src\main.cpp',
    'src\ui\theme.cpp',
    'src\ui\main_window.cpp',
    'src\ui\game_window.cpp',
    'src\ui\records_window.cpp'
)
$commonFlags = @('--target=x86_64-windows-gnu', '-std=c++20', '-O2', '-fno-exceptions', '-DUNICODE', '-D_UNICODE', '-I', (Join-Path $root 'src'), '-I', $sqliteDir)

Write-Host '[3/4] Building YiJing.exe...'
$appOut = Join-Path $distDir 'YiJing.exe'
& $zig c++ @commonFlags @uiSources @coreSources $sqliteObj $res -o $appOut `
    -lgdiplus -lole32 -luuid -lcomctl32 -luser32 -lgdi32 -lkernel32 `
    '-Wl,--subsystem,windows' '-Wl,--entry=WinMainCRTStartup'
if ($LASTEXITCODE -ne 0) { throw 'Application build failed' }
Write-Host "Built $appOut"

if ($Test) {
    Write-Host '[4/4] Building and running engine/database tests...'
    $testSources = @('tests\test_engines.cpp') + $coreSources
    $testOut = Join-Path $buildDir 'tests.exe'
    & $zig c++ @commonFlags @testSources $sqliteObj -o $testOut
    if ($LASTEXITCODE -ne 0) { throw 'Test build failed' }
    & $testOut
    if ($LASTEXITCODE -ne 0) { throw 'Tests failed' }
} else {
    Write-Host '[4/4] Build complete.'
}
