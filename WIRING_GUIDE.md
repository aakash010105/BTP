# Custom ESC (`Test06.1`) — Complete Verified Wiring Guide

All pinouts below are verified directly against [12.pdf](12.pdf), the `Test06.1` Gerbers, your `BlackPill STM32F411CEU6`, `ST-Link V2`, and `XJX-135` (`MT6816`) module.

---

## 1. Power & Motor Connections (Page 2 of `12.pdf`)

| PCB Pad / Terminal | Connect To | Limits & Notes |
| :--- | :--- | :--- |
| **`J1` Pin 2 (`PVDD`)** | Battery **`+`** (Red) | **3S–4S LiPo max (`9.0 V – 16.8 V`)**. Do **not** exceed 4S (`D5` is `SMBJ20A`, 20 V standoff). |
| **`J1` Pin 1 (`GND`)** | Battery **`-`** (Black) | Common power ground. |
| **`A1`, `B1`, `C1`** | 2807-1500KV 3 motor wires | Any order (swapping any two reverses motor direction; encoder calibration handles polarity). |

> **Important:** The PCB has **no** 5V/3.3V buck regulator from `PVDD`. Logic power (`+3.3V`) must come from **one** of: USB-C on BlackPill, `5V` on `Power_FC1`, **or** `3.3V` from ST-Link (never two `3.3V` sources at once).

---

## 2. ST-Link V2 ↔ BlackPill SWD Header (Flashing & Debug)

Use 4 female-to-female Dupont wires from the ST-Link V2 10-pin header (match the diagram printed on your ST-Link casing) to the **4-pin SWD header on the BlackPill** (`3V3`, `DIO`, `SCK`, `GND`):

| ST-Link V2 Pin | → | BlackPill SWD Pin | Notes |
| :--- | :---: | :--- | :--- |
| **`SWDIO`** | → | **`DIO`** | Required |
| **`SWCLK`** | → | **`SCK`** | Required |
| **`GND`** | → | **`GND`** | Required |
| **`3.3V`** | → | **`3V3`** | **ONLY** connect if BlackPill USB-C and `Power_FC1` `5V` are **disconnected**. |

*(Leave `RST`, `SWIM`, and `5.0V` on the ST-Link V2 unconnected.)*

---

## 3. `XJX-135` (`MT6816`) Encoder ↔ ESC PCB

Connect `MT6816_Encoder1` (5-pin header):
- Pin 1 **`GND`** ← `JP2` `GND` (**Green**)
- Pin 2 **`OUTA`** (`PB5`) ← `JP1` `A` (**Red**)
- Pin 3 **`OUTB`** (`PB4`) ← `JP1` `B` (**Brown**)
- Pin 4 **`OUTZ`** (`PB3`) ← `JP1` `Z` (**Black**) — **never** connect `Z` to `3.3V`!
- Pin 5 **`+3.3V`** ← `JP2` `VDD` (**Orange**)

---

## 4. Flight Controller ↔ `Power_FC1` (DShot150 / 300 / 600)

| `Power_FC1` Pin | PCB Silkscreen / Net | STM32 Pin | Connect To (Flight Controller) |
| :--- | :--- | :--- | :--- |
| Pin 1 | `GND` | `GND` | FC `GND` |
| Pin 2 | `UART TX` (via `R3` `330 Ω`) | `PB7` (`TIM4_CH2`) | Leave unconnected (or spare UART RX) |
| Pin 3 | `UART RX` (via `R2` `330 Ω`) | **`PB6` (`TIM4_CH1`)** | **FC Motor / DShot Signal Output** |
| Pin 4 | `5V` | `5V` | FC `5V` (optional: powers BlackPill if USB-C is unplugged) |

---

## 5. Status LEDs Reference (on ESC PCB)

| LED | Color | Net | Normal Operating Meaning |
| :--- | :--- | :--- | :--- |
| **`D1`** | **Green** | `+3.3V` | **ON** when BlackPill `3.3V` logic rail is powered. |
| **`D4`** | **Blue** | `PVDD` | **ON** when battery power is connected to `J1`. *(Glows dimly at ~2.6 V if only `3.3V` is powered due to `DRV8305` `VREG → PVDD` backfeed.)* |
| **`D3`** | **Orange** | `EN_GATE` (`PB0`) | **ON** when firmware enables the `DRV8305` gate driver. |
| **`D2`** | **Red** | `NFAULT` (`PB1`) | **OFF** during normal operation. **ON** if `DRV8305` is disabled, in UVLO (`PVDD < 4.4 V`), or has a fault. |
