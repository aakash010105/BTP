#include "foc.h"
#include "esc_config.h"
#include <math.h>

#define INV_SQRT3_F 0.57735026919f
#define SQRT3_2_F   0.86602540378f

static float clampf(float x, float lo, float hi) {
    if (x < lo) return lo;
    if (x > hi) return hi;
    return x;
}

void FOC_Init(FOC_State *foc) {
    /* Bandwidth-based PI tuning: Kp = L * bw, Ki = R * bw */
    foc->kp_id = MOTOR_LS_H * FOC_CURRENT_BW_RAD_S;
    foc->ki_id = MOTOR_RS_OHM * FOC_CURRENT_BW_RAD_S;
    foc->kp_iq = foc->kp_id;
    foc->ki_iq = foc->ki_id;

    FOC_ResetIntegrators(foc);
    foc->duty_a = 0.0f;
    foc->duty_b = 0.0f;
    foc->duty_c = 0.0f;
}

void FOC_ResetIntegrators(FOC_State *foc) {
    foc->int_d = 0.0f;
    foc->int_q = 0.0f;
    foc->v_d = 0.0f;
    foc->v_q = 0.0f;
}

static void write_svpwm(FOC_State *foc, TIM_HandleTypeDef *htim1,
                        float v_alpha, float v_beta, float vbus_v) {
    if (vbus_v < 1.0f) {
        vbus_v = 1.0f;
    }

    float va = v_alpha;
    float vb = -0.5f * v_alpha + SQRT3_2_F * v_beta;
    float vc = -0.5f * v_alpha - SQRT3_2_F * v_beta;

    float vmax = va;
    if (vb > vmax) vmax = vb;
    if (vc > vmax) vmax = vc;

    float vmin = va;
    if (vb < vmin) vmin = vb;
    if (vc < vmin) vmin = vc;

    float v_offset = -0.5f * (vmax + vmin);
    float inv_vbus = 1.0f / vbus_v;

    /* Clamp upper duty <= MAX_MODULATION_DUTY so all 3 low-side FETs stay ON >= 4 us */
    float da = clampf(0.5f + (va + v_offset) * inv_vbus, 0.02f, MAX_MODULATION_DUTY);
    float db = clampf(0.5f + (vb + v_offset) * inv_vbus, 0.02f, MAX_MODULATION_DUTY);
    float dc = clampf(0.5f + (vc + v_offset) * inv_vbus, 0.02f, MAX_MODULATION_DUTY);

    foc->duty_a = da;
    foc->duty_b = db;
    foc->duty_c = dc;

    /* Hardware mapping from 12.pdf:
     *   PA10 (TIM1_CH3) -> INHA
     *   PA9  (TIM1_CH2) -> INHB
     *   PA8  (TIM1_CH1) -> INHC */
    __HAL_TIM_SET_COMPARE(htim1, TIM_CHANNEL_3, (uint32_t)(da * (float)PWM_ARR));
    __HAL_TIM_SET_COMPARE(htim1, TIM_CHANNEL_2, (uint32_t)(db * (float)PWM_ARR));
    __HAL_TIM_SET_COMPARE(htim1, TIM_CHANNEL_1, (uint32_t)(dc * (float)PWM_ARR));
}

void FOC_Step(FOC_State *foc,
              TIM_HandleTypeDef *htim1,
              float i_a, float i_b, float i_c,
              float vbus_v,
              float elec_angle_rad,
              float id_ref_a, float iq_ref_a) {
    foc->i_a = i_a;
    foc->i_b = i_b;
    foc->i_c = i_c;

    /* Amplitude-invariant Clarke transform */
    foc->i_alpha = (2.0f / 3.0f) * (i_a - 0.5f * (i_b + i_c));
    foc->i_beta  = INV_SQRT3_F * (i_b - i_c);

    float s = sinf(elec_angle_rad);
    float c = cosf(elec_angle_rad);

    /* Park transform */
    foc->i_d =  foc->i_alpha * c + foc->i_beta * s;
    foc->i_q = -foc->i_alpha * s + foc->i_beta * c;

    /* Current PI controllers with circular voltage limit & back-calculation anti-windup */
    float err_d = id_ref_a - foc->i_d;
    float err_q = iq_ref_a - foc->i_q;

    float v_max = vbus_v * INV_SQRT3_F * MAX_MODULATION_DUTY;

    float vd_unclamped = foc->kp_id * err_d + foc->int_d;
    float vq_unclamped = foc->kp_iq * err_q + foc->int_q;

    float v_mag = sqrtf(vd_unclamped * vd_unclamped + vq_unclamped * vq_unclamped);
    if (v_mag > v_max && v_mag > 1e-6f) {
        float scale = v_max / v_mag;
        foc->v_d = vd_unclamped * scale;
        foc->v_q = vq_unclamped * scale;
    } else {
        foc->v_d = vd_unclamped;
        foc->v_q = vq_unclamped;
        foc->int_d += foc->ki_id * err_d * FOC_DT_S;
        foc->int_q += foc->ki_iq * err_q * FOC_DT_S;
    }

    /* Inverse Park transform */
    float v_alpha = foc->v_d * c - foc->v_q * s;
    float v_beta  = foc->v_d * s + foc->v_q * c;

    write_svpwm(foc, htim1, v_alpha, v_beta, vbus_v);
}

void FOC_ApplyOpenLoopVoltage(FOC_State *foc,
                              TIM_HandleTypeDef *htim1,
                              float v_d, float v_q,
                              float vbus_v,
                              float elec_angle_rad) {
    float s = sinf(elec_angle_rad);
    float c = cosf(elec_angle_rad);
    float v_alpha = v_d * c - v_q * s;
    float v_beta  = v_d * s + v_q * c;
    write_svpwm(foc, htim1, v_alpha, v_beta, vbus_v);
}
