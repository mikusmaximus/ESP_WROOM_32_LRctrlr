#pragma once

#include <Arduino.h>

// Runtime-adjustable calibration values, persisted in ESP32 flash (NVS).
// Defaults come from config.h; each SET command saves immediately.
namespace Settings
{
    struct Values
    {
        float thermSupplyV;      // divider supply V_s (V)
        float tRefC;             // reference temperature T_ref (degC)
        float tempcoVPerC;       // APD breakdown tempco k (V/degC)
        float slopeVPerCode;     // HV stage calibration slope (V/code)
        float offsetV;           // HV stage calibration offset (V)
        uint16_t maxDacCode;     // absolute DAC ceiling
        bool biasCalibrated;     // slope entered by user (not the nominal)
        bool supplyMeasured;     // V_s entered by user (not the nominal)
    };

    // Load saved values (or defaults if none are stored).
    void initialize();

    const Values &get();

    // Each setter validates, applies and saves. Returns false if rejected.
    bool setThermSupply(float volts);
    bool setTRef(float celsius);
    bool setTempco(float voltsPerC);
    bool setSlope(float voltsPerCode);
    bool setOffset(float volts);
    bool setMaxDacCode(long code);

    // Restore config.h defaults and save.
    void restoreDefaults();
}
