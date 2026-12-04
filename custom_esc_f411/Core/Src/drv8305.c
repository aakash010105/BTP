#include "drv8305.h"
#include "esc_config.h"

static void delay_ns_approx(volatile uint32_t loops) {
    while (loops--) {
        __NOP();
    }
}

void SPI2_SetClockPolarity(SPI_HandleTypeDef *hspi, bool cpol_high) {
    uint32_t desired = cpol_high ? SPI_CR1_CPOL : 0U;
    if ((hspi->Instance->CR1 & SPI_CR1_CPOL) == desired) {
        return;
    }

    while (hspi->Instance->SR & SPI_SR_BSY) {
    }
    __HAL_SPI_DISABLE(hspi);

    if (cpol_high) {
        hspi->Instance->CR1 |= SPI_CR1_CPOL;
        hspi->Init.CLKPolarity = SPI_POLARITY_HIGH;
    } else {
        hspi->Instance->CR1 &= ~SPI_CR1_CPOL;
        hspi->Init.CLKPolarity = SPI_POLARITY_LOW;
    }

    __HAL_SPI_ENABLE(hspi);
    delay_ns_approx(15); /* Let SCLK settle before pulling CS low */
}

static uint16_t drv8305_spi_xfer(SPI_HandleTypeDef *hspi, uint16_t tx_word) {
    uint16_t rx_word = 0;

    SPI2_SetClockPolarity(hspi, false); /* DRV8305 = SPI Mode 1 (CPOL=0, CPHA=1) */

    HAL_GPIO_WritePin(DRV_NSCS_PORT, DRV_NSCS_PIN, GPIO_PIN_RESET);
    delay_ns_approx(10);
    HAL_SPI_TransmitReceive(hspi, (uint8_t *)&tx_word, (uint8_t *)&rx_word, 1, 10);
    delay_ns_approx(10);
    HAL_GPIO_WritePin(DRV_NSCS_PORT, DRV_NSCS_PIN, GPIO_PIN_SET);
    delay_ns_approx(60); /* >= 500 ns t_CSH between frames */

    return rx_word;
}

uint16_t DRV8305_ReadReg(SPI_HandleTypeDef *hspi, uint8_t addr) {
    uint16_t frame = (1U << 15) | (((uint16_t)(addr & 0x0FU)) << 11);
    return drv8305_spi_xfer(hspi, frame) & 0x07FFU;
}

void DRV8305_WriteReg(SPI_HandleTypeDef *hspi, uint8_t addr, uint16_t data11) {
    uint16_t frame = (((uint16_t)(addr & 0x0FU)) << 11) | (data11 & 0x07FFU);
    (void)drv8305_spi_xfer(hspi, frame);
}

void DRV8305_ClearFaults(SPI_HandleTypeDef *hspi) {
    uint16_t op = DRV8305_ReadReg(hspi, DRV8305_REG_IC_OP);
    op |= (1U << 1); /* D1 = CLR_FLTS */
    DRV8305_WriteReg(hspi, DRV8305_REG_IC_OP, op);
}

void DRV8305_SetDCCalibration(SPI_HandleTypeDef *hspi, bool enable) {
    uint16_t reg = DRV8305_ReadReg(hspi, DRV8305_REG_SHUNT_CTRL);
    if (enable) {
        reg |= (0x07U << 8);  /* DC_CAL_CH1..3 = 1 */
    } else {
        reg &= ~(0x07U << 8); /* DC_CAL_CH1..3 = 0 */
    }
    DRV8305_WriteReg(hspi, DRV8305_REG_SHUNT_CTRL, reg);
}

void DRV8305_ReadFaults(SPI_HandleTypeDef *hspi, DRV8305_FaultStatus *out) {
    out->reg01_warn = DRV8305_ReadReg(hspi, DRV8305_REG_WARN_WD);
    out->reg02_vds  = DRV8305_ReadReg(hspi, DRV8305_REG_OV_VDS_FAULTS);
    out->reg03_ic   = DRV8305_ReadReg(hspi, DRV8305_REG_IC_FAULTS);
    out->reg04_vgs  = DRV8305_ReadReg(hspi, DRV8305_REG_VGS_FAULTS);
}

bool DRV8305_IsFaultActive(void) {
    return HAL_GPIO_ReadPin(DRV_NFAULT_PORT, DRV_NFAULT_PIN) == GPIO_PIN_RESET;
}

static uint16_t csa_gain_bits(float gain_vv) {
    if (gain_vv >= 79.0f) return 0x03U;
    if (gain_vv >= 39.0f) return 0x02U;
    if (gain_vv >= 19.0f) return 0x01U;
    return 0x00U; /* 10 V/V */
}

bool DRV8305_Init(SPI_HandleTypeDef *hspi) {
    /* Ensure both chip-select lines idle HIGH */
    HAL_GPIO_WritePin(DRV_NSCS_PORT, DRV_NSCS_PIN, GPIO_PIN_SET);
    HAL_GPIO_WritePin(ENC_CSN_PORT, ENC_CSN_PIN, GPIO_PIN_SET);

    /* Power-cycle / reset EN_GATE */
    HAL_GPIO_WritePin(DRV_EN_GATE_PORT, DRV_EN_GATE_PIN, GPIO_PIN_RESET);
    HAL_Delay(5);
    HAL_GPIO_WritePin(DRV_EN_GATE_PORT, DRV_EN_GATE_PIN, GPIO_PIN_SET);
    HAL_Delay(10); /* Wait for charge pump & internal regulators */

    /* Check PWRGD (PB2) */
    if (HAL_GPIO_ReadPin(DRV_PWRGD_PORT, DRV_PWRGD_PIN) == GPIO_PIN_RESET) {
        return false;
    }

    DRV8305_ClearFaults(hspi);
    HAL_Delay(1);

    /* Reg 0x07 (Gate Drive Control):
     *   Preserve defaults except set PWM_MODE[8:7] = 0b01 (3-PWM mode; INLx tied to GND)
     *   and DEAD_TIME[6:4] = 0b010 (~105 ns digital dead time) */
    uint16_t reg07 = DRV8305_ReadReg(hspi, DRV8305_REG_GATE_CTRL);
    reg07 &= ~((0x03U << 7) | (0x07U << 4));
    reg07 |= (0x01U << 7) | (0x02U << 4);
    DRV8305_WriteReg(hspi, DRV8305_REG_GATE_CTRL, reg07);

    /* Verify SPI write actually stuck (catches SPI wiring / PVDD_UVLO issues) */
    uint16_t reg07_readback = DRV8305_ReadReg(hspi, DRV8305_REG_GATE_CTRL);
    if ((reg07_readback & (0x03U << 7)) != (0x01U << 7)) {
        return false;
    }

    /* Reg 0x0A (Shunt Amplifier Control): set identical gain on CS1, CS2, CS3 */
    uint16_t g = csa_gain_bits(DRV8305_CSA_GAIN_VV);
    uint16_t reg0a = DRV8305_ReadReg(hspi, DRV8305_REG_SHUNT_CTRL);
    reg0a &= ~0x003FU;
    reg0a |= (g << 4) | (g << 2) | g;
    DRV8305_WriteReg(hspi, DRV8305_REG_SHUNT_CTRL, reg0a);

    DRV8305_ClearFaults(hspi);
    return !DRV8305_IsFaultActive();
}
