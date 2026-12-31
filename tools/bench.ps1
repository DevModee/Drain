# Mide el proceso real: memoria en bandeja, CPU en reposo y apertura del panel.
# Usa el perfil sintético de tools/demo.ps1, con un análisis ya hecho. No toca los datos de Drain de la cuenta.
param(
    [Parameter(Mandatory)][string]$Exe,
    [Parameter(Mandatory)][string]$Root,
    [string]$Data = "$Root\datos",
    [int]$Settle = 60,
    [int]$Idle = 60,
    [int]$Opens = 10
)
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [Text.Encoding]::UTF8
Add-Type -Namespace DrainBench -Name Win -MemberDefinition @'
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern System.IntPtr FindWindowW(string cls, string title);
[DllImport("user32.dll")] public static extern bool PostMessageW(System.IntPtr h, uint msg, System.IntPtr w, System.IntPtr l);
'@
$trace = "$Root\traza-bench.txt"
if (-not (Test-Path "$Data\estado.json")) { throw "Falta $Data\estado.json: abrí Drain con --data $Data y --home $Root\casa, elegí carpetas y analizá una vez." }
$sha = [Security.Cryptography.SHA256]::Create().ComputeHash([Text.Encoding]::UTF8.GetBytes($Data.ToLower()))
$key = (-join ($sha | ForEach-Object { $_.ToString('x2') })).Substring(0, 12)

function Get-Tray { [DrainBench.Win]::FindWindowW("DrainTray-$key", [NullString]::Value) }
function Send-Tray([uint32]$msg, [int64]$l) { [void][DrainBench.Win]::PostMessageW((Get-Tray), $msg, [IntPtr]::Zero, [IntPtr]$l) }
function Send-Click { Send-Tray 0x8001 0x10400 }
function Get-Opens { @(Get-Content $trace -Encoding UTF8 | Where-Object { $_ -match '^panel (\d+) us' } | ForEach-Object { [int64]([regex]::Match($_, '\d+').Value) / 1000 }) }
function Get-Freed { @(Get-Content $trace -Encoding UTF8 | Where-Object { $_ -eq 'panel liberado' }).Count }
function Get-Memory {
    $p = Get-CimInstance Win32_PerfRawData_PerfProc_Process -Filter "IDProcess=$($proc.Id)"
    [pscustomobject]@{ Private = $p.WorkingSetPrivate / 1MB; Commit = $p.PrivateBytes / 1MB }
}
# Promedio sobre la capacidad de todos los núcleos lógicos.
function Get-IdleCpu {
    $proc.Refresh(); $a = $proc.TotalProcessorTime.TotalMilliseconds
    $clock = [Diagnostics.Stopwatch]::StartNew()
    Start-Sleep $Idle
    $proc.Refresh(); $b = $proc.TotalProcessorTime.TotalMilliseconds
    100 * ($b - $a) / $clock.Elapsed.TotalMilliseconds / [Environment]::ProcessorCount
}
function Show-State([string]$when) {
    $m = Get-Memory
    $cpu = Get-IdleCpu
    '{0}: {1:N1} MB de trabajo privado, {2:N1} MB comprometidos, CPU {3:N4} %' -f $when, $m.Private, $m.Commit, $cpu
}

$cpu = Get-CimInstance Win32_Processor
$gpu = Get-CimInstance Win32_VideoController | Select-Object -First 1
$os = Get-CimInstance Win32_OperatingSystem
"$($cpu.Name.Trim()), $([Environment]::ProcessorCount) hilos, $([math]::Round($os.TotalVisibleMemorySize / 1MB)) GB"
"$($gpu.Name), controlador $($gpu.DriverVersion)"
"Windows $($os.Version). Ejecutable: $([math]::Round((Get-Item $Exe).Length / 1MB, 2)) MB"

$proc = Start-Process $Exe -PassThru -ArgumentList '--tray', '--data', "`"$Data`"", '--home', "`"$Root\casa`"", '--trace', "`"$trace`""
try {
    Start-Sleep $Settle
    Show-State 'En bandeja, sin abrir el panel'
    Send-Click
    Start-Sleep 2
    'Primera apertura, en frío: {0:N1} ms' -f (Get-Opens)[0]
    'Panel abierto y quieto, CPU {0:N4} %' -f (Get-IdleCpu)
    Send-Click
    Start-Sleep 1
    for ($i = 0; $i -lt $Opens; $i++) { Send-Click; Start-Sleep 1; Send-Click; Start-Sleep 1 }
    $warm = (Get-Opens)[1..$Opens] | Sort-Object
    $mid = ($warm[[math]::Floor(($Opens - 1) / 2)] + $warm[[math]::Floor($Opens / 2)]) / 2
    'Reapertura con la ventana lista: mediana {0:N1} ms, mínimo {1:N1}, máximo {2:N1} ({3} veces)' -f $mid, $warm[0], $warm[-1], $warm.Count
    'Panel escondido, ventana todavía lista: {0:N1} MB de trabajo privado' -f (Get-Memory).Private
    # A los 30 s la ventana y la placa se liberan. Desde ahí se cuenta el reposo.
    Start-Sleep (31 + $Settle)
    Show-State 'En bandeja, después de abrir y cerrar'
    $cold = foreach ($i in 1..5) {
        $n = (Get-Opens).Count
        $freed = Get-Freed
        Send-Click; Start-Sleep 2
        (Get-Opens)[$n]
        Send-Click
        $limit = [Diagnostics.Stopwatch]::StartNew()
        while ((Get-Freed) -eq $freed) {
            if ($limit.Elapsed.TotalSeconds -gt 40) { throw 'La ventana no se liberó.' }
            Start-Sleep 1
        }
    }
    $cold = $cold | Sort-Object
    'Reapertura con la ventana ya liberada: mediana {0:N1} ms, mínimo {1:N1}, máximo {2:N1} (5 veces)' -f $cold[2], $cold[0], $cold[-1]
} finally {
    Send-Tray 0x10 0
    if (-not $proc.WaitForExit(5000)) { 'Drain no cerró en 5 s.' }
}
