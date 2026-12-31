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
Invoke-Blood build drain.main -o "$out/drain.exe"

$version = [regex]::Match((Get-Content package.blood -Raw), 'version: "([^"]+)"').Groups[1].Value
[IO.File]::WriteAllText("$PWD\$out\VERSION.txt", "Drain $version`nWindows 11 x64`n")
Copy-Item docs\GUIA.md "$out\GUIA.md"
New-Item -ItemType Directory -Force "$out\tools" | Out-Null
Copy-Item tools\demo.ps1 "$out\tools\demo.ps1"
$lines = foreach ($name in 'drain.exe', 'GUIA.md', 'VERSION.txt', 'tools/demo.ps1') { '{0}  {1}' -f (Get-FileHash "$out\$name" -Algorithm SHA256).Hash.ToLower(), $name }
[IO.File]::WriteAllText("$PWD\$out\SHA256SUMS.txt", ($lines -join "`n") + "`n")
$lines
