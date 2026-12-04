#include "mt6816.h"
#include "drv8305.h"
#include "esc_config.h"

#define TWO_PI_F 6.28318530718f

static float wrap_2pi(float angle) {
    while (angle >= TWO_PI_F) angle -= TWO_PI_F;
    while (angle < 0.0f)      angle += TWO_PI_F;
    return angle;
}

static uint16_t mt6816_spi_read16(SPI_HandleTypeDef *hspi, uint16_t cmd16) {
    uint16_t rx = 0;

    /* Ensure DRV8305 CS is HIGH before talking to MT6816 */
    HAL_GPIO_WritePin(DRV_NSCS_PORT, DRV_NSCS_PIN, GPIO_PIN_SET);
    SPI2_SetClockPolarity(hspi, true); /* MT6816 = SPI Mode 3 (CPOL=1, CPHA=1) */

    HAL_GPIO_WritePin(ENC_CSN_PORT, ENC_CSN_PIN, GPIO_PIN_RESET);
    __NOP(); __NOP(); __NOP();
    HAL_SPI_TransmitReceive(hspi, (uint8_t *)&cmd16, (uint8_t *)&rx, 1, 2);
    __NOP(); __NOP(); __NOP();
    HAL_GPIO_WritePin(ENC_CSN_PORT, ENC_CSN_PIN, GPIO_PIN_SET);

    return rx;
}

void MT6816_Init(MT6816_Handle *enc, SPI_HandleTypeDef *hspi, TIM_HandleTypeDef *htim_abz) {
    enc->hspi = hspi;
    enc->htim_abz = htim_abz;
    enc->raw_angle = 0;
    enc->mech_angle_rad = 0.0f;
    enc->elec_angle_rad = 0.0f;
    enc->zero_elec_offset = 0.0f;
    enc->direction = 1;
    enc->mag_ok = true;
    enc->spi_err_count = 0;

#if (ESC_ENCODER_MODE == ENCODER_MODE_ABZ)
    enc->z_synced = false;
    if (htim_abz != NULL) {
        __HAL_TIM_SET_COUNTER(htim_abz, 0);
        HAL_TIM_Encoder_Start(htim_abz, TIM_CHANNEL_ALL);
    }
#else
    enc->z_synced = true;
    HAL_GPIO_WritePin(ENC_CSN_PORT, ENC_CSN_PIN, GPIO_PIN_SET);
#endif
}

bool MT6816_Update(MT6816_Handle *enc) {
#if (ESC_ENCODER_MODE == ENCODER_MODE_SPI)
    /* Read 0x03 (MSB angle[13:6]) and 0x04 (LSB angle[5:0] | NoMag | Parity) */
    uint8_t msb = (uint8_t)(mt6816_spi_read16(enc->hspi, 0x8300U) & 0x00FFU);
    uint8_t lsb = (uint8_t)(mt6816_spi_read16(enc->hspi, 0x8400U) & 0x00FFU);

    uint16_t raw16 = ((uint16_t)msb << 8) | lsb;

    /* Even parity check across all 16 bits */
    if (__builtin_parity(raw16) != 0) {
        enc->spi_err_count++;
        return false;
    }

    enc->mag_ok = ((lsb & 0x02U) == 0U);
    if (!enc->mag_ok) {
        enc->spi_err_count++;
        return false;
    }

    enc->raw_angle = raw16 >> 2; /* 14-bit angle [0..16383] */
    enc->mech_angle_rad = ((float)enc->raw_angle) * (TWO_PI_F / 16384.0f);
#else
    /* ABZ hardware quadrature counter via TIM3 (PB4/PB5) */
    uint32_t cnt = __HAL_TIM_GET_COUNTER(enc->htim_abz) % MT6816_ABZ_CPR;
    enc->raw_angle = (uint16_t)cnt;
    enc->mech_angle_rad = ((float)cnt) * (TWO_PI_F / (float)MT6816_ABZ_CPR);
    enc->mag_ok = true;
#endif

    float elec = ((float)enc->direction) * ((float)MOTOR_POLE_PAIRS) * enc->mech_angle_rad - enc->zero_elec_offset;
    enc->elec_angle_rad = wrap_2pi(elec);
    return true;
}

void MT6816_OnIndexPulse(MT6816_Handle *enc) {
#if (ESC_ENCODER_MODE == ENCODER_MODE_ABZ)
    if (enc->htim_abz != NULL) {
        __HAL_TIM_SET_COUNTER(enc->htim_abz, 0);
        enc->z_synced = true;
    }
#else
    (void)enc;
#endif
}
