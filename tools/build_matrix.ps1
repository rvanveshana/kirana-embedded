param(
    [string]$KiranaExe = ''
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

if ([string]::IsNullOrWhiteSpace($KiranaExe)) {
    $cmd = Get-Command kirana -ErrorAction SilentlyContinue
    if ($cmd) {
        $KiranaExe = $cmd.Source
    } else {
        $fallback = Join-Path (Split-Path -Parent (Split-Path -Parent $root)) 'ZIG\ravi\zig-out\bin\kirana.exe'
        if (Test-Path -LiteralPath $fallback) {
            $KiranaExe = $fallback
        } else {
            throw 'kirana executable not found in PATH. Pass -KiranaExe <path>'
        }
    }
}

$outRoot = Join-Path $env:TEMP ("kirana_emb_matrix_" + [Guid]::NewGuid().ToString('N').Substring(0, 8))
New-Item -ItemType Directory -Force -Path $outRoot | Out-Null

$boards = @(
    @{ Name = 'stm32f411_blackpill'; Map = 'boards/stm32/stm32f411_blackpill/board.map.json'; Rtos = $true },
    @{ Name = 'stm32h743_nucleo';    Map = 'boards/stm32/stm32h743_nucleo/board.map.json';    Rtos = $true },
    @{ Name = 'rp2040_pico';         Map = 'boards/rp2040/pico/board.map.json';               Rtos = $true },
    @{ Name = 'nrf52840_dk';         Map = 'boards/nrf52/nrf52840_dk/board.map.json';         Rtos = $true },
    @{ Name = 'samd21_zero';         Map = 'boards/samd/samd21_zero/board.map.json';          Rtos = $true },
    @{ Name = 'esp32c3_devkit';      Map = 'boards/esp32/esp32c3_devkit/board.map.json';      Rtos = $true },
    @{ Name = 'esp32c6_devkit';      Map = 'boards/esp32/esp32c6_devkit/board.map.json';      Rtos = $true },
    @{ Name = 'ch32v003_evt';        Map = 'boards/riscv/ch32v003_evt/board.map.json';        Rtos = $false }
)

$drivers = @(
    'drivers/sensors/bme280.krn',
    'drivers/sensors/mpu6050.krn',
    'drivers/display/ssd1306.krn',
    'drivers/storage/w25q_flash.krn',
    'drivers/protocol/modbus_rtu.krn'
)

$passed = 0
$rows = @()

try {
    Write-Output "Using kirana: $KiranaExe"
    Write-Output "=== 1. Standalone Flashable Firmware Matrix (.bin + .hex + .elf) ==="
    foreach ($b in $boards) {
        $mapPath = Join-Path $root $b.Map
        $ex1 = Join-Path $root 'examples/01_blink_uart_cli/main.krn'
        $ex2 = Join-Path $root 'examples/02_sensor_telemetry_node/main.krn'

        $bin1 = Join-Path $outRoot "$($b.Name)_cli.bin"
        $hex1 = Join-Path $outRoot "$($b.Name)_cli.hex"
        $bin2 = Join-Path $outRoot "$($b.Name)_telemetry.bin"

        & $KiranaExe build --embedded --map $mapPath $ex1 -o $bin1 | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "Failed building CLI .bin for $($b.Name)" }
        & $KiranaExe build --embedded --map $mapPath $ex1 -o $hex1 | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "Failed building CLI .hex for $($b.Name)" }
        & $KiranaExe build --embedded --map $mapPath $ex2 -o $bin2 | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "Failed building telemetry .bin for $($b.Name)" }

        $rtosLen = '-'
        if ($b.Rtos) {
            $ex3 = Join-Path $root 'examples/03_freertos_multitask/main.krn'
            $bin3 = Join-Path $outRoot "$($b.Name)_rtos.bin"
            & $KiranaExe build --embedded --map $mapPath $ex3 -o $bin3 | Out-Null
            if ($LASTEXITCODE -ne 0) { throw "Failed building RTOS .bin for $($b.Name)" }
            $rtosLen = "$((Get-Item -LiteralPath $bin3).Length) B"
            $passed++
        }

        $b1Len = (Get-Item -LiteralPath $bin1).Length
        $h1Len = (Get-Item -LiteralPath $hex1).Length
        $b2Len = (Get-Item -LiteralPath $bin2).Length
        if ($b1Len -le 0 -or $h1Len -le 0 -or $b2Len -le 0) {
            throw "Empty output artifact for $($b.Name)"
        }
        $rows += [PSCustomObject]@{
            Board         = $b.Name
            'CLI .bin'    = "$b1Len B"
            'CLI .hex'    = "$h1Len B"
            'Sensor .bin' = "$b2Len B"
            'RTOS .bin'   = $rtosLen
        }
        $passed += 3
    }

    Write-Output "=== 2. ESP-IDF Wi-Fi + BLE Static Library (.a + .h) ==="
    $espMap = Join-Path $root 'boards/esp32/esp32c3_devkit/esp_idf.map.json'
    $espSrc = Join-Path $root 'examples/04_wifi_ble_iot_node/main.krn'
    $espLib = Join-Path $outRoot 'libkirana_app.a'
    & $KiranaExe build --embedded --static-lib --map $espMap $espSrc -o $espLib | Out-Null
    if ($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath $espLib) -or !(Test-Path -LiteralPath (Join-Path $outRoot 'libkirana_app.h'))) {
        throw 'Failed building ESP-IDF static library (.a + .h)'
    }
    $passed++

    Write-Output "=== 3. Portable Pure-Kirana Driver Suite (ARM Cortex-M4 + RISC-V 32) ==="
    $m4Map = Join-Path $root 'boards/stm32/stm32f411_blackpill/board.map.json'
    $rvMap = Join-Path $root 'boards/esp32/esp32c3_devkit/board.map.json'
    foreach ($drv in $drivers) {
        $drvPath = Join-Path $root $drv
        $stem = [IO.Path]::GetFileNameWithoutExtension($drv)
        $oM4 = Join-Path $outRoot "${stem}_m4.o"
        $oRv = Join-Path $outRoot "${stem}_rv32.o"
        & $KiranaExe build --embedded --map $m4Map $drvPath -o $oM4 | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "Driver $drv failed on Cortex-M4" }
        & $KiranaExe build --embedded --map $rvMap $drvPath -o $oRv | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "Driver $drv failed on RISC-V 32" }
        $passed += 2
    }

    $rows | Format-Table -AutoSize
    Write-Output "ESP-IDF libkirana_app.a: $((Get-Item -LiteralPath $espLib).Length) B (+ libkirana_app.h)"
    Write-Output "Build matrix PASSED: $passed artifacts compiled across $($boards.Count) boards and $($drivers.Count) drivers."
} finally {
    if (Test-Path -LiteralPath $outRoot) {
        Remove-Item -Recurse -Force -LiteralPath $outRoot
    }
}
