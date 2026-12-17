#include "Settings.h"

#include <Preferences.h>
#include <math.h>

#include "config.h"

namespace Settings
{
    static const char *NVS_NAMESPACE = "biasctl";
    static constexpr uint32_t STORE_VERSION = 1;

    static Values values;
    static Preferences prefs;

    static void loadDefaults()
    {
        values.thermSupplyV = DEFAULT_THERM_SUPPLY_V;
        values.tRefC = DEFAULT_T_REF_C;
        values.tempcoVPerC = DEFAULT_BIAS_TEMPCO_V_PER_C;
        values.slopeVPerCode = DEFAULT_BIAS_SLOPE_V_PER_CODE;
        values.offsetV = DEFAULT_BIAS_OFFSET_V;
        values.maxDacCode = DEFAULT_MAX_DAC_CODE;
        values.biasCalibrated = false;
        values.supplyMeasured = false;
    }

    static void save()
    {
        if (!prefs.begin(NVS_NAMESPACE, false))
            return;

        prefs.putUInt("ver", STORE_VERSION);
        prefs.putFloat("vs", values.thermSupplyV);
        prefs.putFloat("tref", values.tRefC);
        prefs.putFloat("k", values.tempcoVPerC);
        prefs.putFloat("slope", values.slopeVPerCode);
        prefs.putFloat("offset", values.offsetV);
        prefs.putUShort("maxcode", values.maxDacCode);
        prefs.putBool("biascal", values.biasCalibrated);
        prefs.putBool("vsmeas", values.supplyMeasured);
        prefs.end();
    }

    void initialize()
    {
        loadDefaults();

        if (!prefs.begin(NVS_NAMESPACE, true))
            return;

        if (prefs.getUInt("ver", 0) == STORE_VERSION)
        {
            values.thermSupplyV = prefs.getFloat("vs", values.thermSupplyV);
            values.tRefC = prefs.getFloat("tref", values.tRefC);
            values.tempcoVPerC = prefs.getFloat("k", values.tempcoVPerC);
            values.slopeVPerCode = prefs.getFloat("slope", values.slopeVPerCode);
            values.offsetV = prefs.getFloat("offset", values.offsetV);
            values.maxDacCode = prefs.getUShort("maxcode", values.maxDacCode);
            values.biasCalibrated = prefs.getBool("biascal", false);
            values.supplyMeasured = prefs.getBool("vsmeas", false);
        }

        prefs.end();
    }

    const Values &get()
    {
        return values;
    }

    bool setThermSupply(float volts)
    {
        if (!isfinite(volts) || volts < 2.5f || volts > 3.6f)
            return false;

        values.thermSupplyV = volts;
        values.supplyMeasured = true;
        save();
        return true;
    }

    bool setTRef(float celsius)
    {
        if (!isfinite(celsius) ||
            celsius < THERM_MIN_VALID_C ||
            celsius > THERM_MAX_VALID_C)
            return false;

        values.tRefC = celsius;
        save();
        return true;
    }

    bool setTempco(float voltsPerC)
    {
        if (!isfinite(voltsPerC) || voltsPerC < 0.0f || voltsPerC > 5.0f)
            return false;

        values.tempcoVPerC = voltsPerC;
        save();
        return true;
    }

    bool setSlope(float voltsPerCode)
    {
        // Positive only: a negative slope would invert the compensation.
        if (!isfinite(voltsPerCode) ||
            voltsPerCode <= 1.0e-6f ||
            voltsPerCode > 0.1f)
            return false;

        values.slopeVPerCode = voltsPerCode;
        values.biasCalibrated = true;
        save();
        return true;
    }

    bool setOffset(float volts)
    {
        if (!isfinite(volts) || fabsf(volts) > 200.0f)
            return false;

        values.offsetV = volts;
        save();
        return true;
    }

    bool setMaxDacCode(long code)
    {
        if (code < 0 || code > DAC_MAX_CODE)
            return false;

        values.maxDacCode = static_cast<uint16_t>(code);
        save();
        return true;
    }

    void restoreDefaults()
    {
        loadDefaults();
        save();
    }
}
