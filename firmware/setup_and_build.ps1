# Setup & build helper for Dual-MCU-Minecraft-Server (bareiron 1.21.8)
$ErrorActionPreference = "Stop"
$fwRoot = Split-Path -Parent $MyInvocation.MyCommand.Path

Write-Host "=== 1. Checking bareiron repo ===" -ForegroundColor Cyan
$bareironDir = Join-Path $fwRoot "third_party\bareiron"
if (-not (Test-Path $bareironDir)) {
    New-Item -ItemType Directory -Force -Path (Split-Path $bareironDir) | Out-Null
    git clone https://github.com/p2r3/bareiron.git $bareironDir
} else {
    Write-Host "bareiron already present at $bareironDir"
}

Write-Host "`n=== 2. Checking toolchains ===" -ForegroundColor Cyan
foreach ($tool in @("git","python","node","java","arm-none-eabi-gcc","cmake","ninja","idf.py")) {
    $cmd = Get-Command $tool -ErrorAction SilentlyContinue
    if ($cmd) {
        Write-Host "  [OK] $tool -> $($cmd.Source)" -ForegroundColor Green
    } else {
        Write-Host "  [MISSING] $tool" -ForegroundColor Yellow
    }
}

Write-Host "`n=== 3. Optional ESP32-C6 build (runs only if idf.py is active) ===" -ForegroundColor Cyan
if (Get-Command "idf.py" -ErrorAction SilentlyContinue) {
    Push-Location (Join-Path $fwRoot "esp32c6_bridge")
    idf.py set-target esp32c6
    idf.py build
    Pop-Location
} else {
    Write-Host "  Skipping U7 build: run inside 'ESP-IDF PowerShell' after installing ESP-IDF v5.x."
}

Write-Host "`n=== 4. Next manual steps ===" -ForegroundColor Cyan
Write-Host "  1) Set WIFI_SSID / WIFI_PASS in firmware\esp32c6_bridge\main\wifi_spi_bridge.c"
Write-Host "  2) Dump MC 1.21.8 registries inside firmware\third_party\bareiron per its README"
Write-Host "  3) Open/import mcu_a and mcu_b in STM32CubeIDE with STM32CubeN6 HAL (48 MHz HSE, SPI1 on U1)"
Write-Host "  4) Flash U7 via J7 (hold SW1 low on reset), U1 via J8, U4 via J9"
