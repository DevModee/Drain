# Creates a made-up profile with projects, agents and caches to try Drain without touching anything real.
# Usage: .\tools\demo.ps1 -Root D:\drain-demo
#       .\drain.exe --data D:\drain-demo\data --home D:\drain-demo\home
# The space is really allocated on the disk: with -Scale 1 it takes about 10 GB.
param(
    [Parameter(Mandatory)][string]$Root,
    [double]$Scale = 1,
    # Second pass: makes some folders bigger so there is something to compare.
    [switch]$Grow
)
$ErrorActionPreference = 'Stop'
$MB = 1MB * $Scale
$old = (Get-Date).AddHours(-3)

function New-Sample([string]$Path, [double]$Size) {
    $dir = Split-Path $Path
    if (-not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Force $dir | Out-Null }
    $f = [IO.File]::Open($Path, 'Create')
    try { $f.SetLength([long]$Size) } finally { $f.Dispose() }
    [IO.File]::SetLastWriteTime($Path, $old)
}

if (-not (Test-Path -LiteralPath $Root)) { New-Item -ItemType Directory $Root | Out-Null; Set-Content (Join-Path $Root 'drain-demo.txt') 'Made-up data for Drain. This folder can be deleted.' }
elseif (-not (Test-Path (Join-Path $Root 'drain-demo.txt'))) { throw 'That folder already exists and is not a Drain demo.' }
$dev = Join-Path $Root 'home\Dev'
$session = 's-hpl67be6wl-1e4vx32-3ukhb8d54wsqndhyy0i80fk0r'

function New-Cargo([string]$At, [double]$Inc, [double]$Deps) {
    New-Sample "$At\Cargo.toml" 400
    New-Sample "$At\src\main.rs" 5000
    New-Sample "$At\target\.rustc_info.json" 900
    New-Sample "$At\target\CACHEDIR.TAG" 177
    New-Sample "$At\target\debug\.cargo-lock" 0
    New-Sample "$At\target\debug\app.exe" (12 * $MB)
    foreach ($i in 1..6) { New-Sample "$At\target\debug\deps\lib$i-02f1a9c3d4e5b6a7.rlib" ($Deps * $MB / 6) }
    foreach ($c in 'app-02m2kwlge0wf9', 'core_util-1xk39fj2ls0qp') {
        New-Sample "$At\target\debug\incremental\$c\s-hpl67be6wl-1e4vx32.lock" 0
        New-Sample "$At\target\debug\incremental\$c\$session\dep-graph.bin" ($Inc * $MB / 4)
        New-Sample "$At\target\debug\incremental\$c\$session\query-cache.bin" ($Inc * $MB / 4)
    }
}
function New-Next([string]$At, [double]$Pack, [double]$Modules) {
    New-Sample "$At\package.json" 900
    New-Sample "$At\pnpm-lock.yaml" 9000
    New-Sample "$At\next.config.mjs" 90
    New-Sample "$At\.next\BUILD_ID" 21
    New-Sample "$At\.next\server\page.js" (20 * $MB)
    New-Sample "$At\.next\cache\webpack\client-development\0.pack.gz" ($Pack * $MB)
    New-Sample "$At\.next\cache\webpack\client-development\index.pack.gz" (2 * $MB)
    New-Sample "$At\.next\cache\fetch-cache\home" (6 * $MB)
    foreach ($i in 1..8) {
        New-Sample "$At\node_modules\package-$i\package.json" 300
        New-Sample "$At\node_modules\package-$i\index.js" ($Modules * $MB / 8)
    }
}

if ($Grow) {
    foreach ($c in 'app-02m2kwlge0wf9') { New-Sample "$dev\atlas\target\debug\incremental\$c\$session\work-products.bin" (640 * $MB) }
    New-Sample "$dev\relay\target\debug\deps\lib7-02f1a9c3d4e5b6a7.rlib" (90 * $MB)
    New-Sample "$dev\storefront\node_modules\package-9\package.json" 300
    New-Sample "$dev\storefront\node_modules\package-9\index.js" (45 * $MB)
    Write-Output 'Growth added. Scan again.'
    return
}

New-Cargo "$dev\atlas" 1100 780
New-Next "$dev\storefront" 310 420
# Projects nobody has touched in a while.
$recent = $old
$old = (Get-Date).AddDays(-47)
New-Cargo "$dev\relay" 260 340
New-Next "$dev\city map" 120 260
$old = (Get-Date).AddDays(-112)
New-Next "$dev\catalog" 90 510
# The folders just created would say otherwise.
foreach ($p in @{ At = 'relay'; Days = 47 }, @{ At = 'city map'; Days = 47 }, @{ At = 'catalog'; Days = 112 }) {
    foreach ($d in Get-ChildItem -LiteralPath "$dev\$($p.At)" -Directory) { $d.LastWriteTime = (Get-Date).AddDays(-$p.Days) }
}
$old = $recent
New-Sample "$dev\hello\package.blood" 300
New-Sample "$dev\hello\package.lock" 200
New-Sample "$dev\hello\build\hello.exe" (2 * $MB)
New-Sample "$dev\clock\app\build.gradle.kts" 700
New-Sample "$dev\clock\app\build\outputs\clock.apk" (60 * $MB)
New-Sample "$dev\clock\app\build\intermediates\dex\classes.dex" (380 * $MB)
New-Sample "$dev\ledger\Ledger.csproj" 600
New-Sample "$dev\ledger\obj\project.assets.json" (4 * $MB)
New-Sample "$dev\ledger\obj\Debug\net9.0\Ledger.dll" (170 * $MB)
New-Sample "$dev\ledger\bin\Debug\net9.0\Ledger.exe" (25 * $MB)
New-Sample "$dev\notes\pyproject.toml" 300
New-Sample "$dev\notes\.venv\pyvenv.cfg" 90
New-Sample "$dev\notes\.venv\Lib\site-packages\numeric\base.pyd" (210 * $MB)
New-Sample "$dev\photos\build\summer.jpg" (30 * $MB)

$profileDir = Join-Path $Root 'home'
New-Cargo "$profileDir\.t3\worktrees\atlas\faster-sync-7f3a" 480 230
Set-Content "$profileDir\.t3\worktrees\atlas\faster-sync-7f3a\.git" "gitdir: $($Root -replace '\\','/')/home/Dev/atlas/.git/worktrees/faster-sync-7f3a"
New-Sample "$profileDir\.t3\worktrees\atlas\faster-sync-7f3a\data\sample.bin" (40 * $MB)
foreach ($p in 'claude', 'codex') {
    $base = "$profileDir\.$p"
    New-Sample "$base\$(if ($p -eq 'claude') { 'projects' } else { 'sessions' })\a\session.jsonl" (85 * $MB)
    New-Sample "$base\cache\downloads.bin" (130 * $MB)
    New-Sample "$base\logs\output.log" (35 * $MB)
    New-Sample "$base\config.toml" 20000
}
New-Sample "$profileDir\AppData\Local\npm-cache\_cacache\content-v2\sha512\ab\packages" (340 * $MB)
New-Sample "$profileDir\AppData\Local\pip\Cache\http-v2\packages" (75 * $MB)
# What each tool shares between projects, and two local models.
New-Sample "$profileDir\.gradle\caches\modules-2\files-2.1\library.jar" (260 * $MB)
foreach ($v in '8.14.3', '9.2.1') { New-Sample "$profileDir\.gradle\wrapper\dists\gradle-$v-bin\10utluxaxniiv4wxiphsi49nj\gradle-$v\lib\gradle.jar" (140 * $MB) }
foreach ($v in 1248, 1260) {
    New-Sample "$profileDir\AppData\Local\ms-playwright\chromium-$v\INSTALLATION_COMPLETE" 0
    New-Sample "$profileDir\AppData\Local\ms-playwright\chromium-$v\chrome-win64\chrome.dll" (230 * $MB)
}
New-Sample "$profileDir\.cache\huggingface\hub\models--demo--small-writer\blobs\weights" (720 * $MB)
New-Sample "$profileDir\.ollama\models\blobs\sha256-aa" (540 * $MB)
$tag = "$profileDir\.ollama\models\manifests\registry.ollama.ai\library\sample\8b"
New-Item -ItemType Directory -Force (Split-Path $tag) | Out-Null
[IO.File]::WriteAllText($tag, '{"layers":[{"digest":"sha256:aa"}]}')
Write-Output "Ready in $Root"
