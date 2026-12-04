#ifndef ESC_CONFIG_H
#define ESC_CONFIG_H

#include <stdint.h>
#include <stdbool.h>

/* ============================================================================
 * Hardware Pin & Parameter Configuration for Custom STM32F411CEU6 + DRV8305 ESC
 * Matches schematic: 12.pdf (BlackPill STM32F411CEU6 + DRV8305NQPHPRQ1)
 * ============================================================================ */

/* --- Encoder Selection (choose ONE) --- */
#define ENCODER_MODE_SPI    1   /* MT6816 on SPI1 header (PB10 CSN + SPI2 PB13/14/15) + 3.3V/GND */
#define ENCODER_MODE_ABZ    2   /* MT6816 on MT6816_Encoder1 header (PB5=A, PB4=B, PB3=Z) */

#define ESC_ENCODER_MODE    ENCODER_MODE_SPI

/* ABZ resolution if ENCODER_MODE_ABZ is selected (MT6816 default is 1024 PPR = 4096 CPR) */
#define MT6816_ABZ_CPR      4096U

/* --- Motor Parameters: 2807 - 1500KV --- */
#define MOTOR_POLE_PAIRS    7U          /* 14-pole / 12N14P standard 2807 motor (verify on bell!) */
#define MOTOR_RS_OHM        0.045f      /* Phase resistance (Ohm) - measure & tune */
#define MOTOR_LS_H          0.000018f   /* Phase inductance (H)   - measure & tune */

/* --- Power Stage & Analog Scaling (from 12.pdf) --- */
#define SHUNT_RESISTANCE_OHM    0.005f  /* R15, R18, R21 = 5 mOhm */
#define DRV8305_CSA_GAIN_VV     20.0f   /* Register 0x0A gain: 10, 20, 40, or 80 V/V */
#define ADC_VREF_V              3.3f
#define ADC_MAX_COUNTS          4095.0f

/* PVDDSENSE: R13 = 34.8k, R14 = 4.99k -> scale = (34.8 + 4.99) / 4.99 */
#define VBUS_DIVIDER_SCALE      7.973948f

/* Safety limits (D5 on PVDD is SMBJ20A -> 20V standoff, max 4S LiPo!) */
#define VBUS_MIN_V              9.0f
#define VBUS_MAX_V              17.8f
#define MAX_PHASE_CURRENT_A     15.0f   /* Max peak Iq (with 20 V/V CSA, saturation is ~16.5 A) */
#define ALIGN_CURRENT_A         2.0f    /* D-axis current used for encoder zero calibration */
#define ALIGN_TIME_MS           600U

/* --- PWM & Control Loop Timing --- */
#define TIM1_CLK_HZ             100000000UL
#define PWM_FREQ_HZ             25000UL
#define PWM_ARR                 (TIM1_CLK_HZ / (2UL * PWM_FREQ_HZ)) /* 2000 for 25 kHz center-aligned */
#define MAX_MODULATION_DUTY     0.90f   /* Leave >= 4 us low-side window for 3-shunt ADC1 sampling */
#define FOC_DT_S                (1.0f / (float)PWM_FREQ_HZ)

/* FOC Current PI Bandwidth (rad/s) */
#define FOC_CURRENT_BW_RAD_S    (2.0f * 3.14159265f * 1000.0f) /* 1 kHz bandwidth */

/* --- DShot Receiver (TIM4_CH1 on PB6 at 100 MHz) --- */
#define TIM4_CLK_HZ             100000000UL
#define DSHOT_FAILSAFE_MS       150U
#define DSHOT_ARM_HOLD_MS       300U

/* --- GPIO Pin Map (STM32F411CEU6 BlackPill) --- */
#define DRV_EN_GATE_PORT        GPIOB
#define DRV_EN_GATE_PIN         GPIO_PIN_0

#define DRV_NFAULT_PORT         GPIOB
#define DRV_NFAULT_PIN          GPIO_PIN_1

#define DRV_PWRGD_PORT          GPIOB
#define DRV_PWRGD_PIN           GPIO_PIN_2

#define DRV_NSCS_PORT           GPIOB
#define DRV_NSCS_PIN            GPIO_PIN_12

#define ENC_CSN_PORT            GPIOB
#define ENC_CSN_PIN             GPIO_PIN_10

#define ENC_Z_PORT              GPIOB
#define ENC_Z_PIN               GPIO_PIN_3

#endif /* ESC_CONFIG_H */
