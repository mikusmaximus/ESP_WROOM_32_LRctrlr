#pragma once

#include <Arduino.h>

namespace Thermistor
{
    // Set true once the temperature conversion is calibrated.
    // Currently, the conversion is only a placeholder.
    constexpr bool TEMPERATURE_CALIBRATED = false;

    // Configure the ADC for thermistor measurements.
    void initialize();

    // Acquire and average a new set of ADC samples.
    void update();

    // Return the latest averaged raw ADC measurement.
    uint16_t getRawADC();

    // Return the nominal ADC voltage.
    float getVoltage();

    // Convert an ADC voltage into a temperature estimate.
    float voltageToTemperature(float voltage);

    // Return the latest temperature estimate.
    float getTemperatureEstimate();

    // Return the latest temperature gradient in degrees per second.
    float getTemperatureGradient();

    // Return whether the temperature conversion is calibrated.
    bool isTemperatureCalibrated();
}