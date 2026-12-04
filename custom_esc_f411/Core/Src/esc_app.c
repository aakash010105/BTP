#include "esc_app.h"
#include "esc_config.h"
#include <math.h>

ESC_Context g_esc;

static float counts_to_amps(uint32_t raw_counts, float offset_counts) {
    /* V_SOx = VREF/2 + GAIN * I_phase * R_shunt (with SPx = GND, SNx = SLx) */
    float dv = ((float)raw_counts - offset_counts) * (ADC_VREF_V / ADC_MAX_COUNTS);
    return dv / (DRV8305_CSA_GAIN_VV * SHUNT_RESISTANCE_OHM);
}

static float counts_to_vbus(uint32_t raw_counts) {
    float v_pin = ((float)raw_counts) * (ADC_VREF_V / ADC_MAX_COUNTS);
    return v_pin * VBUS_DIVIDER_SCALE;
}

static void pwm_outputs_enable(bool enable) {
    if (enable) {
        HAL_TIM_PWM_Start(g_esc.htim1, TIM_CHANNEL_1);
        HAL_TIM_PWM_Start(g_esc.htim1, TIM_CHANNEL_2);
        HAL_TIM_PWM_Start(g_esc.htim1, TIM_CHANNEL_3);
    } else {
        __HAL_TIM_SET_COMPARE(g_esc.htim1, TIM_CHANNEL_1, 0);
        __HAL_TIM_SET_COMPARE(g_esc.htim1, TIM_CHANNEL_2, 0);
        __HAL_TIM_SET_COMPARE(g_esc.htim1, TIM_CHANNEL_3, 0);
        HAL_TIM_PWM_Stop(g_esc.htim1, TIM_CHANNEL_1);
        HAL_TIM_PWM_Stop(g_esc.htim1, TIM_CHANNEL_2);
        HAL_TIM_PWM_Stop(g_esc.htim1, TIM_CHANNEL_3);
    }
}

static void calibrate_adc_offsets(void) {
    /* Short CSA inputs internally via DRV8305 DC_CAL bits to measure zero-current midpoint */
    DRV8305_SetDCCalibration(g_esc.hspi2, true);
    HAL_Delay(2);

    const uint32_t samples = 64U;
    uint32_t sum_a = 0, sum_b = 0, sum_c = 0;

    for (uint32_t i = 0; i < samples; i++) {
        HAL_ADCEx_InjectedStart(g_esc.hadc1);
        HAL_ADCEx_InjectedPollForConversion(g_esc.hadc1, 5);
        sum_a += HAL_ADCEx_InjectedGetValue(g_esc.hadc1, ADC_INJECTED_RANK_1);
        sum_b += HAL_ADCEx_InjectedGetValue(g_esc.hadc1, ADC_INJECTED_RANK_2);
        sum_c += HAL_ADCEx_InjectedGetValue(g_esc.hadc1, ADC_INJECTED_RANK_3);
    }

    DRV8305_SetDCCalibration(g_esc.hspi2, false);

    g_esc.offset_a_counts = (float)sum_a / (float)samples;
    g_esc.offset_b_counts = (float)sum_b / (float)samples;
    g_esc.offset_c_counts = (float)sum_c / (float)samples;
}

static bool align_encoder(void) {
    g_esc.state = ESC_STATE_ALIGNING;

    /* Ensure PWM is running at safe open-loop alignment voltage */
    pwm_outputs_enable(true);

#if (ESC_ENCODER_MODE == ENCODER_MODE_ABZ)
    /* Spin slowly open-loop until MT6816 index pulse Z fires */
    float theta = 0.0f;
    uint32_t t0 = HAL_GetTick();
    while (!g_esc.enc.z_synced) {
        FOC_ApplyOpenLoopVoltage(&g_esc.foc, g_esc.htim1, 0.0f, 1.2f, g_esc.vbus_v, theta);
        theta += 0.02f;
        HAL_Delay(1);
        if ((HAL_GetTick() - t0) > 2000U) {
            pwm_outputs_enable(false);
            return false;
        }
    }
#endif

    /* Lock rotor to electrical 0 deg using modest Vd (~1.0 V; tune if motor is too hot/weak) */
    float v_align = 1.0f;
    FOC_ApplyOpenLoopVoltage(&g_esc.foc, g_esc.htim1, v_align, 0.0f, g_esc.vbus_v, 0.0f);
    HAL_Delay(ALIGN_TIME_MS);

    if (!MT6816_Update(&g_esc.enc)) {
        pwm_outputs_enable(false);
        return false;
    }
    float mech_0 = g_esc.enc.mech_angle_rad;

    /* Advance electrical angle by +90 deg (+PI/2) to detect encoder polarity (+1 or -1) */
    for (int i = 1; i <= 50; i++) {
        float ang = (1.5707963f * (float)i) / 50.0f;
        FOC_ApplyOpenLoopVoltage(&g_esc.foc, g_esc.htim1, v_align, 0.0f, g_esc.vbus_v, ang);
        HAL_Delay(4);
    }
    if (!MT6816_Update(&g_esc.enc)) {
        pwm_outputs_enable(false);
        return false;
    }
    float mech_90 = g_esc.enc.mech_angle_rad;

    float d_mech = mech_90 - mech_0;
    if (d_mech > 3.14159265f)  d_mech -= 6.2831853f;
    if (d_mech < -3.14159265f) d_mech += 6.2831853f;

    g_esc.enc.direction = (d_mech >= 0.0f) ? 1 : -1;
    g_esc.enc.zero_elec_offset = (float)g_esc.enc.direction * (float)MOTOR_POLE_PAIRS * mech_0;

    pwm_outputs_enable(false);
    FOC_ResetIntegrators(&g_esc.foc);
    return true;
}

void ESC_Init(TIM_HandleTypeDef *htim1,
              TIM_HandleTypeDef *htim3,
              TIM_HandleTypeDef *htim4,
              SPI_HandleTypeDef *hspi2,
              ADC_HandleTypeDef *hadc1) {
    g_esc.htim1 = htim1;
    g_esc.htim3 = htim3;
    g_esc.htim4 = htim4;
    g_esc.hspi2 = hspi2;
    g_esc.hadc1 = hadc1;

    g_esc.state = ESC_STATE_INIT;
    g_esc.fault = ESC_FAULT_NONE;
    g_esc.open_loop_test_enable = false;
    g_esc.open_loop_vq = 1.2f;
    g_esc.open_loop_elec_speed_rad_s = 120.0f;
    g_esc.open_loop_angle = 0.0f;

    FOC_Init(&g_esc.foc);
    MT6816_Init(&g_esc.enc, hspi2, htim3);

    if (!DRV8305_Init(hspi2)) {
        DRV8305_ReadFaults(hspi2, &g_esc.drv_faults);
        g_esc.fault = ESC_FAULT_DRV8305;
        g_esc.state = ESC_STATE_FAULT;
        return;
    }

    /* Start TIM1_CH4 trigger near ARR peak BEFORE ADC1 injected reads */
    __HAL_TIM_SET_COMPARE(htim1, TIM_CHANNEL_4, PWM_ARR - 2U);
    HAL_TIM_OC_Start(htim1, TIM_CHANNEL_4);

    calibrate_adc_offsets();

    /* Sample initial Vbus before enabling power stage */
    HAL_ADCEx_InjectedStart(hadc1);
    HAL_ADCEx_InjectedPollForConversion(hadc1, 5);
    g_esc.vbus_v = counts_to_vbus(HAL_ADCEx_InjectedGetValue(hadc1, ADC_INJECTED_RANK_4));

    if (g_esc.vbus_v < VBUS_MIN_V || g_esc.vbus_v > VBUS_MAX_V) {
        g_esc.fault = ESC_FAULT_VBUS_RANGE;
        g_esc.state = ESC_STATE_FAULT;
        return;
    }

    if (!align_encoder()) {
        g_esc.fault = ESC_FAULT_ENCODER;
        g_esc.state = ESC_STATE_FAULT;
        return;
    }

    /* Re-ensure TIM1_CH4 is running after align_encoder() stopped CH1..CH3 */
    HAL_TIM_OC_Start(htim1, TIM_CHANNEL_4);

    /* Switch ADC1 from software polling to hardware TIM1_CC4 trigger + interrupt */
    HAL_ADCEx_InjectedStart_IT(hadc1);
    DShot_Init(&g_esc.dshot, htim4);

    g_esc.state = ESC_STATE_DISARMED;
}

void ESC_Loop(void) {
    uint32_t now = HAL_GetTick();
    DShot_ServiceState(&g_esc.dshot, now);

    if (g_esc.state == ESC_STATE_FAULT) {
        pwm_outputs_enable(false);
        return;
    }

    if (DRV8305_IsFaultActive()) {
        pwm_outputs_enable(false);
        g_esc.fault = ESC_FAULT_DRV8305;
        g_esc.state = ESC_STATE_FAULT;
        DRV8305_ReadFaults(g_esc.hspi2, &g_esc.drv_faults);
        return;
    }

    if (g_esc.open_loop_test_enable) {
        if (g_esc.state != ESC_STATE_ARMED) {
            g_esc.state = ESC_STATE_ARMED;
            pwm_outputs_enable(true);
        }
        return;
    }

    if (g_esc.dshot.armed && g_esc.dshot.throttle_raw >= 48U) {
        if (g_esc.state != ESC_STATE_ARMED) {
            FOC_ResetIntegrators(&g_esc.foc);
            g_esc.state = ESC_STATE_ARMED;
            pwm_outputs_enable(true);
        }
    } else {
        if (g_esc.state == ESC_STATE_ARMED) {
            pwm_outputs_enable(false);
            FOC_ResetIntegrators(&g_esc.foc);
            g_esc.state = ESC_STATE_DISARMED;
        }
    }
}

/* ============================================================================
 * STM32 HAL Interrupt Callbacks
 * ============================================================================ */

void HAL_ADCEx_InjectedConvCpltCallback(ADC_HandleTypeDef *hadc) {
    if (hadc->Instance != ADC1) {
        return;
    }

    float ia = counts_to_amps(HAL_ADCEx_InjectedGetValue(hadc, ADC_INJECTED_RANK_1), g_esc.offset_a_counts);
    float ib = counts_to_amps(HAL_ADCEx_InjectedGetValue(hadc, ADC_INJECTED_RANK_2), g_esc.offset_b_counts);
    float ic = counts_to_amps(HAL_ADCEx_InjectedGetValue(hadc, ADC_INJECTED_RANK_3), g_esc.offset_c_counts);
    g_esc.vbus_v = counts_to_vbus(HAL_ADCEx_InjectedGetValue(hadc, ADC_INJECTED_RANK_4));

    if (g_esc.vbus_v < VBUS_MIN_V || g_esc.vbus_v > VBUS_MAX_V) {
        pwm_outputs_enable(false);
        g_esc.fault = ESC_FAULT_VBUS_RANGE;
        g_esc.state = ESC_STATE_FAULT;
        return;
    }

    if (fabsf(ia) > (MAX_PHASE_CURRENT_A + 2.0f) ||
        fabsf(ib) > (MAX_PHASE_CURRENT_A + 2.0f) ||
        fabsf(ic) > (MAX_PHASE_CURRENT_A + 2.0f)) {
        pwm_outputs_enable(false);
        g_esc.fault = ESC_FAULT_OVERCURRENT;
        g_esc.state = ESC_STATE_FAULT;
        return;
    }

    if (g_esc.state != ESC_STATE_ARMED) {
        return;
    }

    if (g_esc.open_loop_test_enable) {
        g_esc.open_loop_angle += g_esc.open_loop_elec_speed_rad_s * FOC_DT_S;
        if (g_esc.open_loop_angle > 6.2831853f) g_esc.open_loop_angle -= 6.2831853f;
        FOC_ApplyOpenLoopVoltage(&g_esc.foc, g_esc.htim1, 0.0f, g_esc.open_loop_vq,
                                 g_esc.vbus_v, g_esc.open_loop_angle);
        return;
    }

    if (!MT6816_Update(&g_esc.enc)) {
        pwm_outputs_enable(false);
        g_esc.fault = ESC_FAULT_ENCODER;
        g_esc.state = ESC_STATE_FAULT;
        return;
    }

    float iq_ref = g_esc.dshot.throttle_norm * MAX_PHASE_CURRENT_A;
    FOC_Step(&g_esc.foc, g_esc.htim1, ia, ib, ic, g_esc.vbus_v,
             g_esc.enc.elec_angle_rad, 0.0f, iq_ref);
}

void HAL_TIM_OC_DelayElapsedCallback(TIM_HandleTypeDef *htim) {
    if (htim->Instance == TIM4 && htim->Channel == HAL_TIM_ACTIVE_CHANNEL_3) {
        DShot_OnIdleTimeoutISR(&g_esc.dshot);
    }
}

void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin) {
    if (GPIO_Pin == ENC_Z_PIN) {
        MT6816_OnIndexPulse(&g_esc.enc);
    }
}
