#ifndef ESC_APP_H
#define ESC_APP_H

#include "stm32f4xx_hal.h"
#include "drv8305.h"
#include "mt6816.h"
#include "dshot.h"
#include "foc.h"

typedef enum {
    ESC_STATE_INIT = 0,
    ESC_STATE_ALIGNING,
    ESC_STATE_DISARMED,
    ESC_STATE_ARMED,
    ESC_STATE_FAULT
} ESC_State;

typedef enum {
    ESC_FAULT_NONE = 0,
    ESC_FAULT_DRV8305,
    ESC_FAULT_VBUS_RANGE,
    ESC_FAULT_OVERCURRENT,
    ESC_FAULT_ENCODER
} ESC_FaultCode;

typedef struct {
    TIM_HandleTypeDef *htim1;
    TIM_HandleTypeDef *htim3;
    TIM_HandleTypeDef *htim4;
    SPI_HandleTypeDef *hspi2;
    ADC_HandleTypeDef *hadc1;

    volatile ESC_State state;
    volatile ESC_FaultCode fault;
    DRV8305_FaultStatus drv_faults;

    MT6816_Handle enc;
    DShot_Handle dshot;
    FOC_State foc;

    volatile float vbus_v;
    volatile float offset_a_counts;
    volatile float offset_b_counts;
    volatile float offset_c_counts;

    /* Set open_loop_test_enable = true in CubeIDE Live Expressions for Stage-3 test */
    volatile bool open_loop_test_enable;
    volatile float open_loop_vq;
    volatile float open_loop_elec_speed_rad_s;
    float open_loop_angle;
} ESC_Context;

extern ESC_Context g_esc;

void ESC_Init(TIM_HandleTypeDef *htim1,
              TIM_HandleTypeDef *htim3,
              TIM_HandleTypeDef *htim4,
              SPI_HandleTypeDef *hspi2,
              ADC_HandleTypeDef *hadc1);

void ESC_Loop(void);

#endif /* ESC_APP_H */
