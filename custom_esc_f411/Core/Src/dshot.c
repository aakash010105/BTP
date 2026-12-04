#include "dshot.h"
#include "esc_config.h"

/* Expected bit period bounds at 100 MHz TIM4 clock:
 *   DShot600: ~167 ticks (1.67 us)
 *   DShot300: ~333 ticks (3.33 us)
 *   DShot150: ~667 ticks (6.67 us) */
#define DSHOT_MIN_PERIOD_TICKS  120U
#define DSHOT_MAX_PERIOD_TICKS  800U

void DShot_Init(DShot_Handle *ds, TIM_HandleTypeDef *htim4) {
    ds->htim = htim4;
    ds->throttle_raw = 0;
    ds->throttle_norm = 0.0f;
    ds->telemetry_req = false;
    ds->armed = false;
    ds->link_alive = false;
    ds->last_valid_ms = 0;
    ds->zero_since_ms = 0;
    ds->valid_frames = 0;
    ds->crc_errors = 0;
    ds->last_period_ticks = 0;

    /* Start CH1 (rising-edge period / slave reset), CH2 DMA (falling-edge pulse width), CH3 OC (15 us idle) */
    HAL_TIM_IC_Start(ds->htim, TIM_CHANNEL_1);
    HAL_TIM_IC_Start_DMA(ds->htim, TIM_CHANNEL_2, ds->dma_buf, DSHOT_FRAME_BITS);
    HAL_TIM_OC_Start_IT(ds->htim, TIM_CHANNEL_3);
}

void DShot_OnIdleTimeoutISR(DShot_Handle *ds) {
    DMA_HandleTypeDef *hdma = ds->htim->hdma[TIM_DMA_ID_CC2];
    if (hdma == NULL) {
        return;
    }

    uint16_t remaining = (uint16_t)__HAL_DMA_GET_COUNTER(hdma);
    uint16_t captured  = DSHOT_FRAME_BITS - remaining;

    if (captured == 0U) {
        return; /* Idle line, no edges received */
    }

    HAL_TIM_IC_Stop_DMA(ds->htim, TIM_CHANNEL_2);

    if (captured == DSHOT_FRAME_BITS) {
        uint16_t period = (uint16_t)__HAL_TIM_GET_COMPARE(ds->htim, TIM_CHANNEL_1);
        if (period >= DSHOT_MIN_PERIOD_TICKS && period <= DSHOT_MAX_PERIOD_TICKS) {
            uint16_t half_bit = period >> 1;
            uint16_t frame = 0;

            for (uint32_t i = 0; i < DSHOT_FRAME_BITS; i++) {
                frame <<= 1;
                if ((uint16_t)ds->dma_buf[i] > half_bit) {
                    frame |= 1U;
                }
            }

            uint16_t payload = frame >> 4;
            uint8_t crc_rx   = (uint8_t)(frame & 0x0FU);
            uint8_t crc_calc = (uint8_t)((payload ^ (payload >> 4) ^ (payload >> 8)) & 0x0FU);

            if (crc_rx == crc_calc) {
                uint16_t thr = payload >> 1;
                ds->throttle_raw = thr;
                ds->telemetry_req = (payload & 0x01U) != 0U;
                ds->throttle_norm = (thr >= 48U) ? ((float)(thr - 48U) / 1999.0f) : 0.0f;
                ds->last_valid_ms = HAL_GetTick();
                ds->link_alive = true;
                ds->valid_frames++;
                ds->last_period_ticks = period;
            } else {
                ds->crc_errors++;
            }
        }
    }

    /* Re-arm DMA for next 16-bit DShot frame */
    HAL_TIM_IC_Start_DMA(ds->htim, TIM_CHANNEL_2, ds->dma_buf, DSHOT_FRAME_BITS);
}

void DShot_ServiceState(DShot_Handle *ds, uint32_t now_ms) {
    if (!ds->link_alive || (now_ms - ds->last_valid_ms) > DSHOT_FAILSAFE_MS) {
        ds->link_alive = false;
        ds->armed = false;
        ds->throttle_raw = 0;
        ds->throttle_norm = 0.0f;
        ds->zero_since_ms = now_ms;
        return;
    }

    if (!ds->armed) {
        if (ds->throttle_raw == 0U) {
            if (ds->zero_since_ms == 0U) {
                ds->zero_since_ms = now_ms;
            } else if ((now_ms - ds->zero_since_ms) >= DSHOT_ARM_HOLD_MS) {
                ds->armed = true;
            }
        } else {
            ds->zero_since_ms = 0U; /* Refuse arming with non-zero throttle */
        }
    }
}
