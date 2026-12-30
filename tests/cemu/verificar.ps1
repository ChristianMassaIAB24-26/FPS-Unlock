# Ejecuta tests/cemu en una copia temporal de Cemu y muestra el resultado.
#   make   (en esta carpeta, con devkitPro)
#   .\verificar.ps1 -Cemu "C:\ruta\a\carpeta\de\Cemu"
param(
    [Parameter(Mandatory)] [string] $Cemu,
    [string] $Trabajo = (Join-Path $env:TEMP "fpstest-cemu")
)
$ErrorActionPreference = "Stop"
$aqui = Split-Path -Parent $MyInvocation.MyCommand.Path

# Copia portable y vacia: no toca partidas ni ajustes de la instalacion original.
if (Test-Path $Trabajo) { Remove-Item -Recurse -Force $Trabajo }
New-Item -ItemType Directory -Force "$Trabajo\portable\sdcard" | Out-Null
Copy-Item "$Cemu\Cemu.exe" $Trabajo
Copy-Item "$Cemu\resources", "$Cemu\gameProfiles" $Trabajo -Recurse
if (Test-Path "$Cemu\portable\settings.xml") {
    Copy-Item "$Cemu\portable\settings.xml" "$Trabajo\portable\settings.xml"
} else { # Cemu recien descargado: ajustes minimos para que no abra el asistente inicial
    '<?xml version="1.0" encoding="UTF-8"?><content><check_update>false</check_update></content>' |
        Set-Content "$Trabajo\portable\settings.xml" -Encoding ascii
}
Copy-Item "$aqui\fpsplugin.rpx" $Trabajo

# La ventana no debe minimizarse: Cemu falla al crear la imagen.
$salida = "$Trabajo\portable\sdcard\fpsplugin.txt"
$p = Start-Process -FilePath "$Trabajo\Cemu.exe" -ArgumentList '-g', "`"$Trabajo\fpsplugin.rpx`"" -WorkingDirectory $Trabajo -PassThru
for ($i = 0; $i -lt 45; $i++) {
    Start-Sleep -Seconds 2
    if ((Test-Path $salida) -and (Select-String -Path $salida -Pattern '^FIN' -Quiet)) { break }
    if ($p.HasExited) { break }
}
if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force; $p.WaitForExit() }
if (-not (Test-Path $salida)) { throw "La prueba no dejo salida" }
$lineas = Get-Content $salida
$lineas
if (-not ($lineas -match '^FIN fallos=0')) { "RESULTADO: FALLO"; exit 1 }
"RESULTADO: CORRECTO"
