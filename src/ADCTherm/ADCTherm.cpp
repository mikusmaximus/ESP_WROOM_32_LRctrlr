#include "ADCTherm.h"

#include <math.h>

#include "config.h"
#include "pins.h"
#include "Settings/Settings.h"

namespace Thermistor
{
    // ADC CONFIGURATION
    constexpr uint8_t ADC_SAMPLE_COUNT = 16;
    constexpr float KELVIN_OFFSET = 273.15f;

    // MEASUREMENT STATE
    static uint16_t rawADC = 0;
    static float nodeVoltage = 0.0f;
    static float resistance = NAN;
    static bool sensorValid = false;
    static bool initialized = false;

    // TEMPERATURE STATE
    static float temperatureEstimate = NAN;
    static float filteredTemperature = NAN;
    static float temperatureGradient = 0.0f;

    // FILTER / GRADIENT STATE
    static float previousFiltered = 0.0f;
    static uint32_t previousMeasurementTimeUs = 0;
    static bool hasPreviousMeasurement = false;

    void initialize()
    {
        analogReadResolution(ADC_RESOLUTION_BITS);
        analogSetPinAttenuation(PIN_THERMISTOR, ADC_11db);

        rawADC = 0;
        nodeVoltage = 0.0f;
        resistance = NAN;
        sensorValid = false;

        temperatureEstimate = NAN;
        filteredTemperature = NAN;
        temperatureGradient = 0.0f;

        previousFiltered = 0.0f;
        previousMeasurementTimeUs = 0;
        hasPreviousMeasurement = false;

        initialized = true;
    }

    // R_th from the divider equation; NAN outside the plausible window.
    static float voltageToResistance(float voltage)
    {
        const float vs = Settings::get().thermSupplyV;
        const float mv = voltage * 1000.0f;

        if (mv < THERM_MIN_VALID_MV ||
            mv > vs * 1000.0f - THERM_MAX_VALID_MARGIN_MV)
            return NAN;

        return THERM_FIXED_RESISTOR_OHMS * voltage / (vs - voltage);
    }

    static float resistanceToTemperature(float r)
    {
        if (!isfinite(r) || r <= 0.0f)
            return NAN;

        const float lnR = logf(r);
        const float invT = SH_A + SH_B * lnR + SH_C * lnR * lnR * lnR;

        return 1.0f / invT - KELVIN_OFFSET;
    }

    float voltageToTemperature(float voltage)
    {
        float r = voltageToResistance(voltage);
        float t = resistanceToTemperature(r);

        if (!isfinite(t))
            return NAN;

        if (THERM_SELF_HEATING_CORRECTION)
        {
            // Power dissipated in the thermistor raises its temperature
            // above its surroundings: dT = V^2 / R / theta.
            t -= (voltage * voltage / r) / THERM_DISSIPATION_W_PER_C;
        }

        return t;
    }

    void update()
    {
        if (!initialized)
            return;

        // Acquire and average calibrated ADC samples (mV).
        uint32_t millivoltSum = 0;

        for (uint8_t i = 0; i < ADC_SAMPLE_COUNT; i++)
        {
            millivoltSum += analogReadMilliVolts(PIN_THERMISTOR);
        }

        rawADC = analogRead(PIN_THERMISTOR);

        nodeVoltage =
            static_cast<float>(millivoltSum) /
            static_cast<float>(ADC_SAMPLE_COUNT) / 1000.0f;

        resistance = voltageToResistance(nodeVoltage);
        temperatureEstimate = voltageToTemperature(nodeVoltage);

        sensorValid =
            isfinite(temperatureEstimate) &&
            temperatureEstimate >= THERM_MIN_VALID_C &&
            temperatureEstimate <= THERM_MAX_VALID_C;

        uint32_t currentTimeUs = micros();

        if (!sensorValid)
        {
            // Keep the last good filtered value; restart the filter
            // cleanly once the sensor recovers.
            temperatureGradient = 0.0f;
            hasPreviousMeasurement = false;
            return;
        }

        if (!hasPreviousMeasurement || !isfinite(filteredTemperature))
        {
            filteredTemperature = temperatureEstimate;
            temperatureGradient = 0.0f;
            hasPreviousMeasurement = true;
        }
        else
        {
            // Unsigned subtraction safely handles micros() rollover.
            uint32_t elapsedTimeUs =
                currentTimeUs - previousMeasurementTimeUs;

            float dt = static_cast<float>(elapsedTimeUs) / 1000000.0f;

            if (dt > 0.0f)
            {
                float alpha = dt / (THERM_FILTER_TAU_S + dt);
                filteredTemperature +=
                    alpha * (temperatureEstimate - filteredTemperature);

                float instantaneous =
                    (filteredTemperature - previousFiltered) / dt;

                // Smooth the derivative with the same time constant.
                temperatureGradient +=
                    alpha * (instantaneous - temperatureGradient);
            }
        }

        previousFiltered = filteredTemperature;
        previousMeasurementTimeUs = currentTimeUs;
    }

    uint16_t getRawADC()
    {
        return rawADC;
    }

    float getVoltage()
    {
        return nodeVoltage;
    }

    float getResistance()
    {
        return resistance;
    }

    float getTemperatureEstimate()
    {
        return temperatureEstimate;
    }

    float getFilteredTemperature()
    {
        return filteredTemperature;
    }

    float getTemperatureGradient()
    {
        return temperatureGradient;
    }

    bool isSensorValid()
    {
        return sensorValid;
    }

    bool isTemperatureCalibrated()
    {
        return Settings::get().supplyMeasured;
    }
}
