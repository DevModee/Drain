# Measures the real process: memory in the tray, idle CPU and opening of the panel.
# Uses the synthetic profile of tools/demo.ps1, already scanned. It does not touch the Drain data of the account.
param(
    [Parameter(Mandatory)][string]$Exe,
    [Parameter(Mandatory)][string]$Root,
    [string]$Data = "$Root\data",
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
$trace = "$Root\bench-trace.txt"
if (-not (Test-Path "$Data\state.json")) { throw "$Data\state.json is missing: open Drain with --data $Data --home $Root\home and let it scan once." }
$sha = [Security.Cryptography.SHA256]::Create().ComputeHash([Text.Encoding]::UTF8.GetBytes($Data.ToLower()))
$key = (-join ($sha | ForEach-Object { $_.ToString('x2') })).Substring(0, 12)

function Get-Tray { [DrainBench.Win]::FindWindowW("DrainTray-$key", [NullString]::Value) }
function Send-Tray([uint32]$msg, [int64]$l) { [void][DrainBench.Win]::PostMessageW((Get-Tray), $msg, [IntPtr]::Zero, [IntPtr]$l) }
function Send-Click { Send-Tray 0x8001 0x10400 }
function Get-Opens { @(Get-Content $trace -Encoding UTF8 | Where-Object { $_ -match '^panel (\d+) us' } | ForEach-Object { [int64]([regex]::Match($_, '\d+').Value) / 1000 }) }
function Get-Freed { @(Get-Content $trace -Encoding UTF8 | Where-Object { $_ -eq 'panel released' }).Count }
function Get-Memory {
    $p = Get-CimInstance Win32_PerfRawData_PerfProc_Process -Filter "IDProcess=$($proc.Id)"
    [pscustomobject]@{ Private = $p.WorkingSetPrivate / 1MB; Commit = $p.PrivateBytes / 1MB }
}
# Average over the capacity of every logical core.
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
    '{0}: {1:N1} MB private working set, {2:N1} MB committed, CPU {3:N4} %' -f $when, $m.Private, $m.Commit, $cpu
}

$cpu = Get-CimInstance Win32_Processor
$gpu = Get-CimInstance Win32_VideoController | Select-Object -First 1
$os = Get-CimInstance Win32_OperatingSystem
"$($cpu.Name.Trim()), $([Environment]::ProcessorCount) threads, $([math]::Round($os.TotalVisibleMemorySize / 1MB)) GB"
"$($gpu.Name), driver $($gpu.DriverVersion)"
"Windows $($os.Version). Executable: $([math]::Round((Get-Item $Exe).Length / 1MB, 2)) MB"

$proc = Start-Process $Exe -PassThru -ArgumentList '--tray', '--data', "`"$Data`"", '--home', "`"$Root\home`"", '--trace', "`"$trace`""
try {
    Start-Sleep $Settle
    Show-State 'In the tray, panel never opened'
    Send-Click
    Start-Sleep 2
    'First opening, cold: {0:N1} ms' -f (Get-Opens)[0]
    'Panel open and idle, CPU {0:N4} %' -f (Get-IdleCpu)
    Send-Click
    Start-Sleep 1
    for ($i = 0; $i -lt $Opens; $i++) { Send-Click; Start-Sleep 1; Send-Click; Start-Sleep 1 }
    $warm = (Get-Opens)[1..$Opens] | Sort-Object
    $mid = ($warm[[math]::Floor(($Opens - 1) / 2)] + $warm[[math]::Floor($Opens / 2)]) / 2
    'Reopening with the window ready: median {0:N1} ms, min {1:N1}, max {2:N1} ({3} times)' -f $mid, $warm[0], $warm[-1], $warm.Count
    'Panel hidden, window still ready: {0:N1} MB private working set' -f (Get-Memory).Private
    # After 30 s the window and the graphics memory are released. Idle time counts from there.
    Start-Sleep (31 + $Settle)
    Show-State 'In the tray, after opening and closing'
    $cold = foreach ($i in 1..5) {
        $n = (Get-Opens).Count
        $freed = Get-Freed
        Send-Click; Start-Sleep 2
        (Get-Opens)[$n]
        Send-Click
        $limit = [Diagnostics.Stopwatch]::StartNew()
        while ((Get-Freed) -eq $freed) {
            if ($limit.Elapsed.TotalSeconds -gt 40) { throw 'The window was not released.' }
            Start-Sleep 1
        }
    }
    $cold = $cold | Sort-Object
    'Reopening with the window released: median {0:N1} ms, min {1:N1}, max {2:N1} (5 times)' -f $cold[2], $cold[0], $cold[-1]
} finally {
    Send-Tray 0x10 0
    if (-not $proc.WaitForExit(5000)) { 'Drain did not close within 5 s.' }
}
