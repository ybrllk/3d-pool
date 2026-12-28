# Fails if the exe needs anything that Windows does not bring itself.
param([Parameter(Mandatory)][string]$Exe)
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -property installationPath
$dumpbin = Get-ChildItem -Recurse -Filter dumpbin.exe "$vs\VC\Tools\MSVC" | Where-Object { $_.FullName -match 'Hostx64\\x64' } | Select-Object -First 1
$deps = & $dumpbin.FullName /dependents $Exe | Select-String '\.dll' | ForEach-Object { $_.ToString().Trim().ToLower() }
Write-Host "DLL imports:`n$($deps -join "`n")"
$bad = $deps | Where-Object { $_ -match '^(msvcp|vcruntime|ucrtbase|libgcc|libstdc|libwinpthread|raylib|glfw)' }
if ($bad) { Write-Error "Non-system runtime DLLs: $bad"; exit 1 }
