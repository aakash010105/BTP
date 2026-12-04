#ifndef DRV8305_H
#define DRV8305_H

#include "stm32f4xx_hal.h"
#include <stdint.h>
#include <stdbool.h>

/* DRV8305 SPI Register Addresses */
#define DRV8305_REG_WARN_WD         0x01
#define DRV8305_REG_OV_VDS_FAULTS   0x02
#define DRV8305_REG_IC_FAULTS       0x03
#define DRV8305_REG_VGS_FAULTS      0x04
#define DRV8305_REG_HS_GATE_CTRL    0x05
#define DRV8305_REG_LS_GATE_CTRL    0x06
#define DRV8305_REG_GATE_CTRL       0x07
#define DRV8305_REG_IC_OP           0x09
#define DRV8305_REG_SHUNT_CTRL      0x0A
#define DRV8305_REG_VREG_CTRL       0x0B
#define DRV8305_REG_VDS_CTRL        0x0C

typedef struct {
    uint16_t reg01_warn;
    uint16_t reg02_vds;
    uint16_t reg03_ic;
    uint16_t reg04_vgs;
} DRV8305_FaultStatus;

/**
 * @brief Ensure SPI2 clock polarity matches target device (CPHA is always 1).
 *        DRV8305 uses Mode 1 (CPOL=0, CPHA=1); MT6816 uses Mode 3 (CPOL=1, CPHA=1).
 */
void SPI2_SetClockPolarity(SPI_HandleTypeDef *hspi, bool cpol_high);

/**
 * @brief Enable DRV8305, verify PWRGD, configure 3-PWM mode (reg 0x07) and CSA gain (reg 0x0A).
 */
bool DRV8305_Init(SPI_HandleTypeDef *hspi);

uint16_t DRV8305_ReadReg(SPI_HandleTypeDef *hspi, uint8_t addr);
void DRV8305_WriteReg(SPI_HandleTypeDef *hspi, uint8_t addr, uint16_t data11);
void DRV8305_ClearFaults(SPI_HandleTypeDef *hspi);
void DRV8305_SetDCCalibration(SPI_HandleTypeDef *hspi, bool enable);
void DRV8305_ReadFaults(SPI_HandleTypeDef *hspi, DRV8305_FaultStatus *out);
bool DRV8305_IsFaultActive(void);

#endif /* DRV8305_H */
