#include "ADCTherm.h"

#include "config.h"
#include "pins.h"

namespace Thermistor
{
    // ADC CONFIGURATION
    constexpr uint8_t ADC_SAMPLE_COUNT = 16;
    constexpr float ADC_REFERENCE_VOLTAGE = 3.3f;

    // PLACEHOLDER TEMPERATURE CONVERSION
    constexpr float TEMPERATURE_CONVERSION_FACTOR = 1.0f;

    // ADC MEASUREMENT STATE
    static uint16_t rawADC = 0;
    static bool initialized = false;

    // TEMPERATURE STATE
    static float temperatureEstimate = 0.0f;
    static float temperatureGradient = 0.0f;

    // GRADIENT CALCULATION STATE
    static float previousTemperature = 0.0f;
    static uint32_t previousMeasurementTimeUs = 0;
    static bool hasPreviousMeasurement = false;

    void initialize()
    {
        analogReadResolution(ADC_RESOLUTION_BITS);
        analogSetPinAttenuation(PIN_THERMISTOR, ADC_11db);

        rawADC = 0;

        temperatureEstimate = 0.0f;
        temperatureGradient = 0.0f;

        previousTemperature = 0.0f;
        previousMeasurementTimeUs = 0;
        hasPreviousMeasurement = false;

        initialized = true;
    }

    void update()
    {
        if (!initialized)
            return;

        // Acquire and average ADC samples.
        uint32_t sampleSum = 0;

        for (uint8_t i = 0; i < ADC_SAMPLE_COUNT; i++)
        {
            sampleSum += analogRead(PIN_THERMISTOR);
        }

        rawADC = static_cast<uint16_t>(
            sampleSum / ADC_SAMPLE_COUNT
        );

        // Calculate the latest temperature estimate.
        temperatureEstimate = voltageToTemperature(getVoltage());

        // Record the actual measurement timestamp.
        uint32_t currentTimeUs = micros();

        if (hasPreviousMeasurement)
        {
            // Unsigned subtraction safely handles micros() rollover.
            uint32_t elapsedTimeUs =
                currentTimeUs - previousMeasurementTimeUs;

            if (elapsedTimeUs > 0)
            {
                float elapsedTimeSeconds =
                    static_cast<float>(elapsedTimeUs) / 1000000.0f;

                temperatureGradient =
                    (temperatureEstimate - previousTemperature) /
                    elapsedTimeSeconds;
            }
        }
        else
        {
            // No previous measurement exists for the first gradient.
            temperatureGradient = 0.0f;
            hasPreviousMeasurement = true;
        }

        // Save the current measurement for the next update.
        previousTemperature = temperatureEstimate;
        previousMeasurementTimeUs = currentTimeUs;
    }

    uint16_t getRawADC()
    {
        return rawADC;
    }

    float getVoltage()
    {
        return ADC_REFERENCE_VOLTAGE *
               (static_cast<float>(rawADC) /
                static_cast<float>(ADC_MAX_COUNTS));
    }

    float voltageToTemperature(float voltage)
    {
        // Placeholder proportional conversion.
        // Replace this when the thermistor calibration is implemented.
        return TEMPERATURE_CONVERSION_FACTOR * voltage;
    }

    float getTemperatureEstimate()
    {
        return temperatureEstimate;
    }

    float getTemperatureGradient()
    {
        return temperatureGradient;
    }

    bool isTemperatureCalibrated()
    {
        return TEMPERATURE_CALIBRATED;
    }
}