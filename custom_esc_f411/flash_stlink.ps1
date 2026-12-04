$ErrorActionPreference = "Stop"

$ProjRoot = $PSScriptRoot
$Elf = Join-Path $ProjRoot "build\custom_esc_f411.elf"
if (-not (Test-Path $Elf)) {
    throw "ELF not found at $Elf. Run build.ps1 first."
}

$ProgCli = "C:\ST\STM32CubeIDE_1.19.0\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.externaltools.cubeprogrammer.win32_2.2.200.202503041107\tools\bin\STM32_Programmer_CLI.exe"

Write-Host "Flashing $Elf via ST-Link V2 (SWD)..."
& $ProgCli -c port=SWD freq=4000 -w $Elf -v -rst
if ($LASTEXITCODE -ne 0) { throw "ST-Link flashing failed (exit $LASTEXITCODE)" }
Write-Host "Flash and reset complete!"
