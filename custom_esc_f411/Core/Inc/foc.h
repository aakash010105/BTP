#ifndef FOC_H
#define FOC_H

#include "stm32f4xx_hal.h"
#include <stdint.h>

typedef struct {
    float kp_id, ki_id;
    float kp_iq, ki_iq;
    float int_d;
    float int_q;

    float i_a, i_b, i_c;
    float i_alpha, i_beta;
    float i_d, i_q;
    float v_d, v_q;
    float duty_a, duty_b, duty_c;
} FOC_State;

void FOC_Init(FOC_State *foc);
void FOC_ResetIntegrators(FOC_State *foc);

/**
 * @brief Run one 25 kHz FOC current-control iteration and update TIM1 CCR1..CCR3.
 */
void FOC_Step(FOC_State *foc,
              TIM_HandleTypeDef *htim1,
              float i_a, float i_b, float i_c,
              float vbus_v,
              float elec_angle_rad,
              float id_ref_a, float iq_ref_a);

/**
 * @brief Open-loop voltage vector output (for alignment or Stage-3 bringup test).
 */
void FOC_ApplyOpenLoopVoltage(FOC_State *foc,
                              TIM_HandleTypeDef *htim1,
                              float v_d, float v_q,
                              float vbus_v,
                              float elec_angle_rad);

#endif /* FOC_H */
