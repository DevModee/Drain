# Crea un perfil ficticio con proyectos, agentes y cachés para probar Drain sin tocar nada real.
# Uso:  .\tools\demo.ps1 -Root D:\drain-demo
#       .\drain.exe --data D:\drain-demo\datos --home D:\drain-demo\casa
# El espacio se reserva de verdad en el disco: con -Scale 1 ocupa cerca de 6 GB.
param(
    [Parameter(Mandatory)][string]$Root,
    [double]$Scale = 1,
    # Segunda pasada: agranda algunas carpetas para que haya variación.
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

if (-not (Test-Path -LiteralPath $Root)) { New-Item -ItemType Directory $Root | Out-Null; Set-Content (Join-Path $Root 'drain-demo.txt') 'Datos ficticios de Drain. Esta carpeta se puede borrar.' }
elseif (-not (Test-Path (Join-Path $Root 'drain-demo.txt'))) { throw 'Esa carpeta ya existe y no es de la demostración.' }
$dev = Join-Path $Root 'casa\Dev'
$session = 's-hpl67be6wl-1e4vx32-3ukhb8d54wsqndhyy0i80fk0r'

function New-Cargo([string]$At, [double]$Inc, [double]$Deps) {
    New-Sample "$At\Cargo.toml" 400
    New-Sample "$At\src\main.rs" 5000
    New-Sample "$At\target\.rustc_info.json" 900
    New-Sample "$At\target\CACHEDIR.TAG" 177
    New-Sample "$At\target\debug\.cargo-lock" 0
    New-Sample "$At\target\debug\app.exe" (12 * $MB)
    foreach ($i in 1..6) { New-Sample "$At\target\debug\deps\lib$i.rlib" ($Deps * $MB / 6) }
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
    New-Sample "$At\.next\cache\fetch-cache\inicio" (6 * $MB)
    foreach ($i in 1..8) { New-Sample "$At\node_modules\paquete-$i\index.js" ($Modules * $MB / 8) }
}

if ($Grow) {
    foreach ($c in 'app-02m2kwlge0wf9') { New-Sample "$dev\atlas\target\debug\incremental\$c\$session\work-products.bin" (640 * $MB) }
    New-Sample "$dev\nube\target\debug\deps\lib7.rlib" (90 * $MB)
    New-Sample "$dev\vitrina\node_modules\paquete-9\index.js" (45 * $MB)
    Write-Output 'Crecimiento agregado. Volvé a analizar.'
    return
}

New-Cargo "$dev\atlas" 1100 780
New-Cargo "$dev\nube" 260 340
New-Next "$dev\vitrina" 310 420
New-Next "$dev\mapa de barrio" 120 260
New-Sample "$dev\saludo\package.blood" 300
New-Sample "$dev\saludo\package.lock" 200
New-Sample "$dev\saludo\build\saludo.exe" (2 * $MB)
New-Sample "$dev\reloj\app\build.gradle.kts" 700
New-Sample "$dev\reloj\app\build\outputs\reloj.apk" (190 * $MB)
New-Sample "$dev\notas\pyproject.toml" 300
New-Sample "$dev\notas\.venv\pyvenv.cfg" 90
New-Sample "$dev\notas\.venv\Lib\site-packages\numerico\base.pyd" (210 * $MB)
New-Sample "$dev\fotos\build\verano.jpg" (30 * $MB)

$casa = Join-Path $Root 'casa'
New-Cargo "$casa\.t3\worktrees\atlas\mejora-7f3a" 480 230
Set-Content "$casa\.t3\worktrees\atlas\mejora-7f3a\.git" "gitdir: $($Root -replace '\\','/')/casa/Dev/atlas/.git/worktrees/mejora-7f3a"
New-Sample "$casa\.t3\worktrees\atlas\mejora-7f3a\datos\muestra.bin" (40 * $MB)
foreach ($p in 'claude', 'codex') {
    $base = "$casa\.$p"
    New-Sample "$base\$(if ($p -eq 'claude') { 'projects' } else { 'sessions' })\a\sesion.jsonl" (85 * $MB)
    New-Sample "$base\cache\descargas.bin" (130 * $MB)
    New-Sample "$base\logs\salida.log" (35 * $MB)
    New-Sample "$base\config.toml" 20000
}
New-Sample "$casa\AppData\Local\npm-cache\_cacache\content-v2\paquetes" (340 * $MB)
New-Sample "$casa\AppData\Local\pip\Cache\http-v2\paquetes" (75 * $MB)
Write-Output "Listo en $Root"
