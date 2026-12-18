# ============================================================
#  instalar_toolchain.ps1 — Prepara arduino-cli + ESP32 para
#  verificar que el firmware compila.
# ============================================================

$ErrorActionPreference = "Stop"
$tools = Join-Path $env:LOCALAPPDATA "arduino-cli-bundle"

New-Item -ItemType Directory -Force $tools | Out-Null
$cli = Join-Path $tools "arduino-cli.exe"

if (-not (Test-Path $cli)) {
    Write-Output "[1/4] Descargando arduino-cli..."
    $zip = Join-Path $tools "arduino-cli.zip"
    Invoke-WebRequest -Uri "https://downloads.arduino.cc/arduino-cli/arduino-cli_latest_Windows_64bit.zip" -OutFile $zip
    Expand-Archive -Path $zip -DestinationPath $tools -Force
    Remove-Item $zip
} else {
    Write-Output "[1/4] arduino-cli ya descargado."
}

& $cli version

Write-Output "[2/4] Configurando indice de cores..."
if (-not (Test-Path (Join-Path $env:USERPROFILE ".arduino15\arduino-cli.yaml"))) {
    & $cli config init
}
& $cli config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
& $cli core update-index

Write-Output "[3/4] Instalando core ESP32 (puede tardar varios minutos)..."
& $cli core install esp32:esp32

Write-Output "[4/4] Instalando librerias..."
& $cli lib install TFT_eSPI ArduinoJson

Write-Output "TOOLCHAIN_LISTO"
