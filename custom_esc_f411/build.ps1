$ErrorActionPreference = "Stop"

$ProjRoot = $PSScriptRoot
$GccBin = "C:\ST\STM32CubeIDE_1.19.0\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.13.3.rel1.win32_1.0.0.202411081344\tools\bin"
$CC      = Join-Path $GccBin "arm-none-eabi-gcc.exe"
$OBJCOPY = Join-Path $GccBin "arm-none-eabi-objcopy.exe"
$SIZE    = Join-Path $GccBin "arm-none-eabi-size.exe"

$BuildDir = Join-Path $ProjRoot "build"
New-Item -ItemType Directory -Force -Path $BuildDir | Out-Null

$Includes = @(
    "-I$ProjRoot\Core\Inc",
    "-I$ProjRoot\Drivers\STM32F4xx_HAL_Driver\Inc",
    "-I$ProjRoot\Drivers\STM32F4xx_HAL_Driver\Inc\Legacy",
    "-I$ProjRoot\Drivers\CMSIS\Device\ST\STM32F4xx\Include",
    "-I$ProjRoot\Drivers\CMSIS\Core\CMSIS\Core\Include"
)

$CFlags = @(
    "-mcpu=cortex-m4", "-mthumb", "-mfpu=fpv4-sp-d16", "-mfloat-abi=hard",
    "-DSTM32F411xE", "-DUSE_HAL_DRIVER",
    "-O2", "-g3", "-Wall", "-Wextra", "-ffunction-sections", "-fdata-sections"
) + $Includes

$HalSrc = "$ProjRoot\Drivers\STM32F4xx_HAL_Driver\Src"
$Sources = @(
    "$ProjRoot\Core\Startup\startup_stm32f411xe.s",
    "$ProjRoot\Core\Src\main.c",
    "$ProjRoot\Core\Src\stm32f4xx_it.c",
    "$ProjRoot\Core\Src\stm32f4xx_hal_msp.c",
    "$ProjRoot\Core\Src\system_stm32f4xx.c",
    "$ProjRoot\Core\Src\drv8305.c",
    "$ProjRoot\Core\Src\mt6816.c",
    "$ProjRoot\Core\Src\dshot.c",
    "$ProjRoot\Core\Src\foc.c",
    "$ProjRoot\Core\Src\esc_app.c",
    "$HalSrc\stm32f4xx_hal.c",
    "$HalSrc\stm32f4xx_hal_cortex.c",
    "$HalSrc\stm32f4xx_hal_rcc.c",
    "$HalSrc\stm32f4xx_hal_rcc_ex.c",
    "$HalSrc\stm32f4xx_hal_pwr.c",
    "$HalSrc\stm32f4xx_hal_pwr_ex.c",
    "$HalSrc\stm32f4xx_hal_flash.c",
    "$HalSrc\stm32f4xx_hal_flash_ex.c",
    "$HalSrc\stm32f4xx_hal_gpio.c",
    "$HalSrc\stm32f4xx_hal_exti.c",
    "$HalSrc\stm32f4xx_hal_dma.c",
    "$HalSrc\stm32f4xx_hal_dma_ex.c",
    "$HalSrc\stm32f4xx_hal_adc.c",
    "$HalSrc\stm32f4xx_hal_adc_ex.c",
    "$HalSrc\stm32f4xx_hal_spi.c",
    "$HalSrc\stm32f4xx_hal_tim.c",
    "$HalSrc\stm32f4xx_hal_tim_ex.c"
)

$Objects = @()
foreach ($src in $Sources) {
    $name = [System.IO.Path]::GetFileNameWithoutExtension($src)
    $obj = Join-Path $BuildDir "$name.o"
    $needCompile = (-not (Test-Path $obj)) -or ((Get-Item $src).LastWriteTime -gt (Get-Item $obj).LastWriteTime)
    if ($needCompile) {
        Write-Host "Compiling $([System.IO.Path]::GetFileName($src))..."
        if ($src.EndsWith(".s")) {
            & $CC -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard -x assembler-with-cpp -c $src -o $obj
        } else {
            & $CC @CFlags -c $src -o $obj
        }
        if ($LASTEXITCODE -ne 0) { throw "Compilation failed on $src" }
    }
    $Objects += $obj
}

$Elf = Join-Path $BuildDir "custom_esc_f411.elf"
$Bin = Join-Path $BuildDir "custom_esc_f411.bin"
$Hex = Join-Path $BuildDir "custom_esc_f411.hex"
$Ld  = Join-Path $ProjRoot "STM32F411CEUX_FLASH.ld"

Write-Host "Linking $Elf..."
& $CC -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard `
    "-T$Ld" "-specs=nano.specs" "-specs=nosys.specs" `
    "-Wl,-Map=$BuildDir\custom_esc_f411.map,--gc-sections" `
    @Objects "-Wl,--start-group" -lc -lm "-Wl,--end-group" -o $Elf
if ($LASTEXITCODE -ne 0) { throw "Linking failed" }

& $OBJCOPY -O binary $Elf $Bin
& $OBJCOPY -O ihex $Elf $Hex
& $SIZE $Elf
Write-Host "Build succeeded: $Elf"
