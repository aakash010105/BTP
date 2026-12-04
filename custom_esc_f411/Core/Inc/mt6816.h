#ifndef MT6816_H
#define MT6816_H

#include "stm32f4xx_hal.h"
#include <stdint.h>
#include <stdbool.h>

typedef struct {
    SPI_HandleTypeDef *hspi;
    TIM_HandleTypeDef *htim_abz;

    uint16_t raw_angle;        /* 0..16383 (SPI) or 0..(CPR-1) (ABZ) */
    float mech_angle_rad;      /* [0, 2*PI) */
    float elec_angle_rad;      /* [0, 2*PI) */
    float zero_elec_offset;    /* Electrical offset calibrated during alignment */
    int8_t direction;          /* +1 or -1 */

    bool mag_ok;               /* False if MT6816 reports weak magnet */
    bool z_synced;             /* True once ABZ index pulse seen (always true in SPI mode) */
    uint32_t spi_err_count;
} MT6816_Handle;

void MT6816_Init(MT6816_Handle *enc, SPI_HandleTypeDef *hspi, TIM_HandleTypeDef *htim_abz);

/**
 * @brief Update mechanical and electrical angle. Call at 25 kHz inside FOC loop.
 * @return true if valid angle reading obtained.
 */
bool MT6816_Update(MT6816_Handle *enc);

/**
 * @brief Call from HAL_GPIO_EXTI_Callback when PB3 (OUTZ) fires (ABZ mode only).
 */
void MT6816_OnIndexPulse(MT6816_Handle *enc);

#endif /* MT6816_H */
