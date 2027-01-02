# Builds dist-release: compiles, tests and writes the version and SHA-256.
# Needs `blood` 0.0.28 in the PATH and the Windows build variables already loaded.
$ErrorActionPreference = 'Stop'
Set-Location (Split-Path $PSScriptRoot)
$out = 'dist-release'
New-Item -ItemType Directory -Force $out | Out-Null
# Without this the compiler uses AVX2, which not every Windows 11 PC has.
$env:BLOOD_CPU = 'generic'

function Invoke-Blood {
    & blood @args
    if ($LASTEXITCODE -ne 0) { throw "blood $args ended with code $LASTEXITCODE" }
}
Invoke-Blood --version
Invoke-Blood check
Invoke-Blood lint
Invoke-Blood test

# The normal link asks for VCRUNTIME140.dll, which a fresh Windows does not bring.
# With the static version placed first and under that name, it stays inside the executable.
$static = $env:LIB -split ';' | Where-Object { $_ } | ForEach-Object { Join-Path $_ 'libvcruntime.lib' } | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $static) { throw 'libvcruntime.lib is not in any LIB folder.' }
New-Item -ItemType Directory -Force build\crt | Out-Null
Copy-Item $static build\crt\vcruntime.lib
$env:LIB = "$PWD\build\crt;$env:LIB"
foreach ($program in @{ Name = 'drain.exe'; Entry = 'drain.main' }, @{ Name = 'drain-cli.exe'; Entry = 'drain.cli.main' }) {
    $path = "$PWD\$out\$($program.Name)"
    Remove-Item $path -ErrorAction SilentlyContinue
    Invoke-Blood build $program.Entry -o "$out/$($program.Name)"
    $bytes = [IO.File]::ReadAllBytes($path)
    if ([Text.Encoding]::ASCII.GetString($bytes) -match '(?i)(vcruntime|msvcp)[0-9_]+\.dll') { throw "$($program.Name) still needs $($Matches[0])." }
    if ($program.Name -eq 'drain-cli.exe') {
        # The package links every program as a window one. This field of the header makes it a console one.
        $field = [BitConverter]::ToInt32($bytes, 0x3c) + 24 + 68
        if ($bytes[$field] -ne 2) { throw 'The subsystem is not where it was expected.' }
        $bytes[$field] = 3
        [IO.File]::WriteAllBytes($path, $bytes)
    }
}

$version = [regex]::Match((Get-Content package.blood -Raw), 'version: "([^"]+)"').Groups[1].Value
[IO.File]::WriteAllText("$PWD\$out\VERSION.txt", "Drain $version`nWindows 11 x64`n")
Copy-Item docs\GUIDE.md, docs\GUIA.md, docs\LICENSES.txt $out
New-Item -ItemType Directory -Force "$out\tools" | Out-Null
Copy-Item tools\demo.ps1 "$out\tools\demo.ps1"
# Both programs together, which is what winget installs.
$zip = "drain-$version-windows-x64.zip"
Remove-Item "$out\drain-*-windows-x64.zip" -ErrorAction SilentlyContinue
Compress-Archive -Path "$out\drain.exe", "$out\drain-cli.exe", LICENSE, "$out\LICENSES.txt", "$out\GUIDE.md" -DestinationPath "$out\$zip"
$lines = foreach ($name in 'drain.exe', 'drain-cli.exe', $zip, 'GUIDE.md', 'GUIA.md', 'LICENSES.txt', 'VERSION.txt', 'tools/demo.ps1') { '{0}  {1}' -f (Get-FileHash "$out\$name" -Algorithm SHA256).Hash.ToLower(), $name }
[IO.File]::WriteAllText("$PWD\$out\SHA256SUMS.txt", ($lines -join "`n") + "`n")
$lines
