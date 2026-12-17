#include "BiasControl.h"

#include <math.h>

#include "config.h"
#include "DAC/DAC.h"
#include "ADCTherm/ADCTherm.h"
#include "Settings/Settings.h"

namespace BiasControl
{
    static Mode mode = Mode::PASSIVE;
    static uint16_t setpoint = 0;
    static uint16_t appliedCode = 0;
    static float correctionVolts = 0.0f;
    static int32_t correctionCodes = 0;
    static bool faultLocked = false;
    static bool holding = false;
    static bool limited = false;
    static uint32_t lastActiveUpdateMs = 0;

    static uint16_t clampCode(int32_t code)
    {
        const int32_t ceiling = Settings::get().maxDacCode;

        if (code < 0)
            return 0;

        if (code > ceiling)
        {
            limited = true;
            return static_cast<uint16_t>(ceiling);
        }

        return static_cast<uint16_t>(code);
    }

    static bool writeOutput(uint16_t code)
    {
        if (faultLocked)
            code = 0;

        if (!DAC::write(code))
            return false;

        appliedCode = code;
        return true;
    }

    // Compute the target output for the current mode and temperature.
    // Returns false if active mode cannot compute one (sensor fault).
    static bool computeTarget(uint16_t &target)
    {
        limited = false;

        if (faultLocked || setpoint == 0)
        {
            correctionVolts = 0.0f;
            correctionCodes = 0;
            target = 0;
            return true;
        }

        if (mode == Mode::PASSIVE)
        {
            correctionVolts = 0.0f;
            correctionCodes = 0;
            target = clampCode(setpoint);
            return true;
        }

        if (!Thermistor::isSensorValid())
            return false;

        const Settings::Values &s = Settings::get();
        const float t = Thermistor::getFilteredTemperature();

        if (!isfinite(t))
            return false;

        float dv = s.tempcoVPerC * (t - s.tRefC);

        if (dv > ACTIVE_MAX_CORRECTION_V)
        {
            dv = ACTIVE_MAX_CORRECTION_V;
            limited = true;
        }
        else if (dv < -ACTIVE_MAX_CORRECTION_V)
        {
            dv = -ACTIVE_MAX_CORRECTION_V;
            limited = true;
        }

        correctionVolts = dv;
        correctionCodes = lroundf(dv / s.slopeVPerCode);
        target = clampCode(static_cast<int32_t>(setpoint) + correctionCodes);
        return true;
    }

    static bool applyNow()
    {
        uint16_t target = appliedCode;

        if (!computeTarget(target))
        {
            // Sensor fault in active mode: hold the present output.
            holding = true;
            return true;
        }

        holding = false;
        return writeOutput(target);
    }

    void initialize()
    {
        mode = Mode::PASSIVE;
        setpoint = 0;
        appliedCode = 0;
        correctionVolts = 0.0f;
        correctionCodes = 0;
        faultLocked = false;
        holding = false;
        limited = false;
        lastActiveUpdateMs = millis();
    }

    void update()
    {
        if (mode != Mode::ACTIVE || faultLocked)
            return;

        uint32_t now = millis();

        if (now - lastActiveUpdateMs < ACTIVE_UPDATE_PERIOD_MS)
            return;

        lastActiveUpdateMs = now;

        uint16_t target = appliedCode;

        if (!computeTarget(target))
        {
            holding = true;
            return;
        }

        holding = false;

        // Skip writes for changes smaller than the deadband, but always
        // honour a request for zero.
        int32_t delta =
            static_cast<int32_t>(target) - static_cast<int32_t>(appliedCode);

        if (target != 0 && abs(delta) < ACTIVE_DEADBAND_CODES)
            return;

        if (!writeOutput(target))
            Serial.println("ERROR: DAC write failed (active update).");
    }

    bool setSetpoint(uint16_t code)
    {
        if (faultLocked && code != 0)
            return false;

        setpoint = code;
        return applyNow();
    }

    bool setMode(Mode newMode)
    {
        mode = newMode;
        lastActiveUpdateMs = millis();
        return applyNow();
    }

    Mode getMode()
    {
        return mode;
    }

    void setFaultLock(bool locked)
    {
        faultLocked = locked;

        if (locked)
        {
            setpoint = 0;
            correctionVolts = 0.0f;
            correctionCodes = 0;
            holding = false;
            limited = false;

            if (!writeOutput(0))
                Serial.println(
                    "CRITICAL ERROR: DAC failed to zero during OPA462 fault."
                );
        }
    }

    bool isFaultLocked()
    {
        return faultLocked;
    }

    uint16_t getSetpoint()
    {
        return setpoint;
    }

    uint16_t getAppliedCode()
    {
        return appliedCode;
    }

    float getCorrectionVolts()
    {
        return correctionVolts;
    }

    int32_t getCorrectionCodes()
    {
        return correctionCodes;
    }

    bool isHolding()
    {
        return holding;
    }

    bool isLimited()
    {
        return limited;
    }

    float codeToBiasVolts(uint16_t code)
    {
        const Settings::Values &s = Settings::get();
        return s.slopeVPerCode * static_cast<float>(code) + s.offsetV;
    }

    const char *modeName(Mode m)
    {
        return (m == Mode::ACTIVE) ? "ACTIVE" : "PASSIVE";
    }
}
