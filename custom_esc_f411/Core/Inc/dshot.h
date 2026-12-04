#ifndef DSHOT_H
#define DSHOT_H

#include "stm32f4xx_hal.h"
#include <stdint.h>
#include <stdbool.h>

#define DSHOT_FRAME_BITS 16U

typedef struct {
    TIM_HandleTypeDef *htim;
    uint32_t dma_buf[DSHOT_FRAME_BITS];

    volatile uint16_t throttle_raw;    /* 0 = disarm, 1..47 = cmds, 48..2047 = throttle */
    volatile float throttle_norm;      /* 0.0f .. 1.0f */
    volatile bool telemetry_req;
    volatile bool armed;
    volatile bool link_alive;

    volatile uint32_t last_valid_ms;
    volatile uint32_t zero_since_ms;
    volatile uint32_t valid_frames;
    volatile uint32_t crc_errors;
    volatile uint16_t last_period_ticks;
} DShot_Handle;

void DShot_Init(DShot_Handle *ds, TIM_HandleTypeDef *htim4);

/**
 * @brief Call from HAL_TIM_OC_DelayElapsedCallback on TIM4 TIM_CHANNEL_3 (15 us idle gap).
 */
void DShot_OnIdleTimeoutISR(DShot_Handle *ds);

/**
 * @brief Update arming & failsafe state. Call from main loop or 1 kHz SysTick.
 */
void DShot_ServiceState(DShot_Handle *ds, uint32_t now_ms);

#endif /* DSHOT_H */
