# Custom STM32F411CEU6 + DRV8305 + MT6816 DShot ESC Firmware

Drop-in firmware modules for **STM32CubeIDE 1.19.0** matching schematic [12.pdf](file:///c:/Users/Aakash%20Raj%20Jindal/Desktop/btp/12.pdf).

---

## 1. Encoder Wiring (MT6816)

Your PCB provides two encoder headers (`MT6816_Encoder1` and `SPI1`). Use **Option A (recommended)** for instant 14-bit absolute angle at 0 RPM:

### Option A — SPI Mode (`ESC_ENCODER_MODE = ENCODER_MODE_SPI`, default)
| MT6816 Pin | Connect to Board Header | STM32 Pin |
| :--- | :--- | :--- |
| `VCC` (3.3V) | `MT6816_Encoder1` Pin 5 (`+3.3V`) | `3V3` |
| `GND` | `MT6816_Encoder1` Pin 1 (`GND`) | `GND` |
| `CSN` | `SPI1` Pin 1 (`CSN`) | `PB10` |
| `SCK` | `SPI1` Pin 2 (`SCLK`) | `PB13` (`SPI2_SCK`) |
| `MISO` (`SDO`) | `SPI1` Pin 3 (`SDO/MISO`) | `PB14` (`SPI2_MISO`) |
| `MOSI` (`SDI`) | `SPI1` Pin 4 (`SDI/MOSI`) | `PB15` (`SPI2_MOSI`) |

> Note: `SPI1` on the PCB silkscreen actually routes to **STM32 `SPI2`** (`PB13/14/15`), shared with `DRV8305` (`PB12` `NSCS`). The firmware automatically switches `CPOL` (`0` for DRV8305, `1` for MT6816).

### Option B — ABZ Quadrature Mode (`ESC_ENCODER_MODE = ENCODER_MODE_ABZ`)
Connect only the 5-pin `MT6816_Encoder1` header:
- Pin 1: `GND`
- Pin 2: `OUTA` → `PB5` (`TIM3_CH2`)
- Pin 3: `OUTB` → `PB4` (`TIM3_CH1`)
- Pin 4: `OUTZ` → `PB3` (`EXTI3`)
- Pin 5: `+3.3V`

---

## 2. STM32CubeIDE 1.19.0 Project Setup (`.ioc` Checklist)

1. **Create Project:** `File → New → STM32 Project` → Target: **`STM32F411CEUx`** (LQFP48/UFQFPN48).
2. **System Core → SYS:**
   - **Debug:** **`Serial Wire`** *(critical so `PB3` and `PB4` are not claimed by JTAG)*.
3. **System Core → RCC:**
   - **HSE:** `Crystal/Ceramic Resonator` (`25 MHz` on WeAct BlackPill).
   - **Clock Configuration:** `HSE (25 MHz)` → PLL `/M=25`, `*N=200`, `/P=2` → **`SYSCLK = 100 MHz`**, `APB1 = 50 MHz` (Timers `100 MHz`), `APB2 = 100 MHz`.
4. **Connectivity → SPI2:**
   - Mode: `Full-Duplex Master`, Hardware NSS: `Disable`
   - Pins: `PB13 = SPI2_SCK`, `PB14 = SPI2_MISO`, `PB15 = SPI2_MOSI`
   - Data Size: **`16 Bits`**, First Bit: `MSB First`
   - Prescaler: **`8`** (`6.25 MHz`), `CPOL = Low`, `CPHA = 2 Edge` (Mode 1).
5. **Timers → TIM1 (3-PWM + ADC Trigger):**
   - Clock Source: `Internal Clock`
   - `CH1` (`PA8` = `INHC`): `PWM Generation CH1`
   - `CH2` (`PA9` = `INHB`): `PWM Generation CH2`
   - `CH3` (`PA10` = `INHA`): `PWM Generation CH3`
   - `CH4`: `Output Compare No Output` (`PWM Mode 2`, Pulse `1998`)
   - Counter Settings: `Prescaler = 0`, `Counter Mode = Center Aligned Mode 1`, `Period (ARR) = 2000` (`25 kHz`).
6. **Timers → TIM4 (DShot150/300/600 Auto-Detect on `PB6`):**
   - Slave Mode: **`Reset Mode`**, Trigger Source: **`TI1FP1`**
   - `CH1` (`PB6` = `Power_FC1` Pin 3): `Input Capture direct mode`, Polarity: `Rising Edge`
   - `CH2`: `Input Capture indirect mode`, Polarity: `Falling Edge`
   - `CH3`: `Output Compare No Output`, Mode: `Frozen` (Timing), Pulse: **`1500`** (`15 µs`)
   - Prescaler: `0`, Counter Period: `65535`
   - **DMA Settings:** Add `TIM4_CH2` → `DMA1 Stream 3`, Direction `Peripheral To Memory`, Mode `Normal`, Data Width `Word` / `Word` (Memory increment ON).
   - **NVIC Settings:** Enable `TIM4 global interrupt`.
7. **Timers → TIM3 (only if using `ENCODER_MODE_ABZ`):**
   - Combined Channels: `Encoder Mode` (`PB4 = TIM3_CH1`, `PB5 = TIM3_CH2`), `Encoder Mode TI1 and TI2`, Period `65535`.
8. **Analog → ADC1:**
   - Enable `IN0` (`PA0`), `IN1` (`PA1`), `IN2` (`PA2`), `IN3` (`PA3`).
   - Clock Prescaler: `PCLK2 divided by 4` (`25 MHz`).
   - **Injected Conversion Mode:**
     - Number Of Conversions: **`4`**, Scan Conversion Mode: `Enable`
     - External Trigger Source: **`Timer 1 Capture Compare 4 event`**, Trigger Detection: `Rising Edge`
     - Rank 1: `IN0` (`SO1`), Rank 2: `IN1` (`SO2`), Rank 3: `IN2` (`SO3`), Rank 4: `IN3` (`PVDDSENSE`) — Sampling Time: `15 Cycles`.
   - **NVIC Settings:** Enable `ADC1 global interrupt` (set higher priority than `TIM4` / `SysTick`, e.g., Preempt Priority `0`).
9. **GPIO:**
   - `PB0`: `GPIO_Output` (`EN_GATE`, Initial Low)
   - `PB1`: `GPIO_Input` (`NFAULT`)
   - `PB2`: `GPIO_Input` (`PWRGD`)
   - `PB10`: `GPIO_Output` (`ENC_CSN`, Initial High)
   - `PB12`: `GPIO_Output` (`DRV_NSCS`, Initial High)
   - `PB3` (if `ENCODER_MODE_ABZ`): `GPIO_EXTI3` (Rising Edge), enable `EXTI3` interrupt.
10. **Project Properties (FPU):**
    - Ensure `MCU GCC Compiler → Settings → Target` uses Hardware FPU (`fpv4-sp-d16`, `-mfloat-abi=hard`), and copy `Core/Inc/*` and `Core/Src/*` into your generated project.
11. **In `main.c`:**
    ```c
    /* USER CODE BEGIN Includes */
    #include "esc_app.h"
    /* USER CODE END Includes */

    /* USER CODE BEGIN 2 */
    ESC_Init(&htim1, &htim3, &htim4, &hspi2, &hadc1);
    /* USER CODE END 2 */

    /* inside while (1): */
    /* USER CODE BEGIN 3 */
    ESC_Loop();
    /* USER CODE END 3 */
    ```

---

## 3. Safe Bring-Up Sequence (Current-Limited Bench PSU at 12 V, 0.5–1.0 A Limit)

1. **Stage 1 (DRV8305 SPI & Fault Check):** Remove motor props (and preferably motor leads first). Flash firmware with ST-Link V2. Confirm `Orange D3` turns ON, `Red D2` turns OFF, and `g_esc.state` advances past `DRV8305_Init` (`g_esc.vbus_v` reads ~12 V in CubeIDE Live Expressions).
2. **Stage 2 (Encoder Check):** Rotate the motor bell by hand in CubeIDE Live Expressions and watch `g_esc.enc.raw_angle` (`0..16383` in SPI mode) and `g_esc.enc.mag_ok == true`.
3. **Stage 3 (Open-Loop Spin Test):** Connect the 2807 motor, set `g_esc.open_loop_test_enable = true` in Live Expressions (or code), verify smooth low-voltage rotation (`1.2 V`), and check that `i_a/i_b/i_c` waveforms match expectations.
4. **Stage 4 (Closed-Loop FOC + DShot):** Set `open_loop_test_enable = false`, connect Flight Controller signal to `Power_FC1` Pin 3 (`PB6`) and `GND` to Pin 1, verify `g_esc.dshot.valid_frames` increments and `g_esc.dshot.armed` turns true at 0 throttle before raising throttle.
