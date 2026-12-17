#pragma once

#include <Arduino.h>

// Thermistor measurement chain (see "Temperature control" notes):
//   ADC -> analogReadMilliVolts() -> V -> R_th = R_f * V / (V_s - V)
//   -> Steinhart-Hart -> T
namespace Thermistor
{
    // Configure the ADC for thermistor measurements.
    void initialize();

    // Acquire and average a new set of ADC samples, update temperature.
    void update();

    // Latest single raw ADC reading (0..4095), for diagnostics.
    uint16_t getRawADC();

    // Averaged, factory-calibrated ADC node voltage (V).
    float getVoltage();

    // Latest thermistor resistance (ohms), NAN if the sensor is invalid.
    float getResistance();

    // Convert an ADC node voltage into temperature (degC). NAN if invalid.
    float voltageToTemperature(float voltage);

    // Latest unfiltered temperature (degC).
    float getTemperatureEstimate();

    // Low-pass filtered temperature used by the control loop (degC).
    float getFilteredTemperature();

    // Temperature gradient of the filtered temperature (degC/s).
    float getTemperatureGradient();

    // True when the reading is within the plausible window.
    bool isSensorValid();

    // True when the divider supply V_s has been measured and entered.
    bool isTemperatureCalibrated();
}
