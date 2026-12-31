# Arma dist-release: compila, prueba y escribe versión y SHA-256.
# Necesita `blood` 0.0.28 en el PATH y las variables de compilación de Windows ya cargadas.
$ErrorActionPreference = 'Stop'
Set-Location (Split-Path $PSScriptRoot)
$out = 'dist-release'
New-Item -ItemType Directory -Force $out | Out-Null
# Sin esto el compilador usa AVX2, que no todos los equipos con Windows 11 tienen.
$env:BLOOD_CPU = 'generic'

function Invoke-Blood {
    & blood @args
    if ($LASTEXITCODE -ne 0) { throw "blood $args terminó con código $LASTEXITCODE" }
}
Invoke-Blood --version
Invoke-Blood check
Invoke-Blood lint
Invoke-Blood test

# El enlazado normal pide VCRUNTIME140.dll, que un Windows recién instalado no trae.
# Con la versión estática puesta primero y con ese nombre, queda adentro del ejecutable.
$static = $env:LIB -split ';' | Where-Object { $_ } | ForEach-Object { Join-Path $_ 'libvcruntime.lib' } | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $static) { throw 'libvcruntime.lib no está en ninguna carpeta de LIB.' }
New-Item -ItemType Directory -Force build\crt | Out-Null
Copy-Item $static build\crt\vcruntime.lib
$env:LIB = "$PWD\build\crt;$env:LIB"
Remove-Item "$out\drain.exe" -ErrorAction SilentlyContinue
Invoke-Blood build drain.main -o "$out/drain.exe"
$text = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes("$PWD\$out\drain.exe"))
if ($text -match '(?i)(vcruntime|msvcp)[0-9_]+\.dll') { throw "El ejecutable todavía necesita $($Matches[0])." }

$version = [regex]::Match((Get-Content package.blood -Raw), 'version: "([^"]+)"').Groups[1].Value
[IO.File]::WriteAllText("$PWD\$out\VERSION.txt", "Drain $version`nWindows 11 x64`n")
Copy-Item docs\GUIA.md "$out\GUIA.md"
New-Item -ItemType Directory -Force "$out\tools" | Out-Null
Copy-Item tools\demo.ps1 "$out\tools\demo.ps1"
$lines = foreach ($name in 'drain.exe', 'GUIA.md', 'VERSION.txt', 'tools/demo.ps1') { '{0}  {1}' -f (Get-FileHash "$out\$name" -Algorithm SHA256).Hash.ToLower(), $name }
[IO.File]::WriteAllText("$PWD\$out\SHA256SUMS.txt", ($lines -join "`n") + "`n")
$lines
