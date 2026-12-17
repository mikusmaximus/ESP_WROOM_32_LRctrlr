#pragma once

#include <Arduino.h>

// --------------------------------------------------
// USB SERIAL CONFIGURATION
// --------------------------------------------------

constexpr uint32_t SERIAL_BAUD_RATE = 115200;


// --------------------------------------------------
// I2C CONFIGURATION
// --------------------------------------------------

constexpr uint32_t I2C_CLOCK_SPEED = 100000;


// --------------------------------------------------
// DAC CONFIGURATION
// --------------------------------------------------

constexpr uint8_t DAC_I2C_ADDRESS = 0x4C;
constexpr float DAC_REFERENCE_VOLTAGE = 2.5f;
constexpr uint16_t DAC_MAX_CODE = 65535;


// --------------------------------------------------
// ADC CONFIGURATION
// --------------------------------------------------

constexpr uint8_t ADC_RESOLUTION_BITS = 12;
constexpr uint16_t ADC_MAX_COUNTS = 4095;


// --------------------------------------------------
// SYSTEM CONFIGURATION
// --------------------------------------------------

enum class PrototypeMode
{
    PROTOTYPE_A,
    PROTOTYPE_B
};

// Safe default: Prototype B does not use the OPA462.
constexpr PrototypeMode DEFAULT_PROTOTYPE_MODE =
    PrototypeMode::PROTOTYPE_B;


// --------------------------------------------------
// CONTROL LOOP CONFIGURATION
// --------------------------------------------------

constexpr uint32_t CONTROL_LOOP_PERIOD_MS = 10;

// --------------------------------------------------
// THERMISTOR CONFIGURATION
// --------------------------------------------------
// Divider: V_s -- Rif6 (10k, HV board) -- ADC node -- NTC (APD board) -- GND
// R_th = R_FIXED * V / (V_s - V)

constexpr float THERM_FIXED_RESISTOR_OHMS = 10000.0f;

// Divider supply. Measure once with a probe at the Rif6/FB1 node and
// set at runtime with "SET VS <volts>" (stored in flash).
constexpr float DEFAULT_THERM_SUPPLY_V = 3.3f;

// Steinhart-Hart coefficients, 1/T[K] = A + B ln R + C (ln R)^3.
// Fitted to Murata NCU18XH103D6SRB datasheet points
// (R25 = 10k, B25/50 = 3380 K, B25/85 = 3434 K, B25/100 = 3455 K).
constexpr float SH_A = 8.739715e-4f;
constexpr float SH_B = 2.537968e-4f;
constexpr float SH_C = 1.823929e-7f;

// Thermistor self-heating correction (dissipation constant ~1 mW/degC).
constexpr bool  THERM_SELF_HEATING_CORRECTION = true;
constexpr float THERM_DISSIPATION_W_PER_C = 1.0e-3f;

// Plausibility window. Outside it the sensor is flagged as faulted
// (open/short cable) and active compensation holds its last output.
constexpr float THERM_MIN_VALID_MV = 50.0f;
constexpr float THERM_MAX_VALID_MARGIN_MV = 50.0f;   // below V_s
constexpr float THERM_MIN_VALID_C = -30.0f;
constexpr float THERM_MAX_VALID_C = 100.0f;

// Low-pass filter time constant for the temperature used in control.
constexpr float THERM_FILTER_TAU_S = 1.0f;


// --------------------------------------------------
// BIAS / THERMAL COMPENSATION CONFIGURATION
// --------------------------------------------------
// Active mode:
//   V_bias(T) = V_bias(T_ref) + k * (T - T_ref)
// With the calibrated line V_bias = slope * code + offset this is
//   code(T) = code_setpoint + k * (T - T_ref) / slope
// so only the slope is needed for compensation; the offset is used
// only to display the estimated bias.

// APD breakdown temperature coefficient (Marktech MTAPD-06-007: 0.6 V/degC).
constexpr float DEFAULT_BIAS_TEMPCO_V_PER_C = 0.6f;

// Reference temperature at which the setpoint is defined (lab
// calibration temperature). "TREF NOW" captures the current reading.
constexpr float DEFAULT_T_REF_C = 25.0f;

// HV stage calibration line. Nominal placeholder (DAC 2.5 V full scale
// x 64 gain); replace with the fitted values via SET SLOPE / SET OFFSET.
constexpr float DEFAULT_BIAS_SLOPE_V_PER_CODE = (2.5f * 64.0f) / 65536.0f;
constexpr float DEFAULT_BIAS_OFFSET_V = 0.0f;

// Absolute DAC ceiling applied in both modes (set below breakdown with
// "SET MAXCODE <code>").
constexpr uint16_t DEFAULT_MAX_DAC_CODE = DAC_MAX_CODE;

// Largest bias correction active mode may apply, in volts.
constexpr float ACTIVE_MAX_CORRECTION_V = 15.0f;

// Active-mode DAC update period and minimum code change worth writing.
constexpr uint32_t ACTIVE_UPDATE_PERIOD_MS = 100;
constexpr uint16_t ACTIVE_DEADBAND_CODES = 2;
