#include "serialCOM.h"

#include <Arduino.h>
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "DAC/DAC.h"
#include "ADCTherm/ADCTherm.h"
#include "Control/BiasControl.h"
#include "Settings/Settings.h"

namespace SerialProtocol
{
    constexpr size_t COMMAND_BUFFER_SIZE = 48;

    static char commandBuffer[COMMAND_BUFFER_SIZE];
    static size_t bufferIndex = 0;
    static bool bufferOverflow = false;

    static EnableRequestHandler enableRequestHandler = nullptr;

    static void resetBuffer()
    {
        bufferIndex = 0;
        bufferOverflow = false;
        commandBuffer[0] = '\0';
    }

    static bool parseFloat(const char *text, float &out)
    {
        char *end = nullptr;
        double v = strtod(text, &end);

        if (end == text || *end != '\0' || !isfinite(v))
            return false;

        out = static_cast<float>(v);
        return true;
    }

    static bool parseLong(const char *text, long &out)
    {
        char *end = nullptr;
        long v = strtol(text, &end, 10);

        if (end == text || *end != '\0')
            return false;

        out = v;
        return true;
    }

    // Returns pointer to the argument if command starts with prefix.
    static const char *matchPrefix(const char *command, const char *prefix)
    {
        size_t n = strlen(prefix);

        if (strncmp(command, prefix, n) != 0)
            return nullptr;

        return command + n;
    }

    static void reportResult(bool ok, const char *what)
    {
        if (ok)
        {
            Serial.printf("OK: %s\n", what);
            sendConfig();
        }
        else
        {
            Serial.printf("ERROR: %s rejected (out of range).\n", what);
        }
    }

    static void handleSetpoint(const char *command)
    {
        long value = 0;

        if (!parseLong(command, value) || value < 0 || value > DAC_MAX_CODE)
        {
            Serial.println("ERROR: Enter an integer from 0 to 65535.");
            return;
        }

        uint16_t code = static_cast<uint16_t>(value);

        if (BiasControl::isFaultLocked() && code != 0)
        {
            Serial.println("ERROR: DAC locked due to OPA462 fault.");
            return;
        }

        if (!BiasControl::setSetpoint(code))
        {
            Serial.println("ERROR: DAC write failed.");
            return;
        }

        uint16_t applied = BiasControl::getAppliedCode();

        // Kept compatible with the original response format.
        Serial.printf(
            "Code: %u | Expected output: %.5f V | Applied: %u | Mode: %s\n",
            code,
            DAC::codeToVoltage(applied),
            applied,
            BiasControl::modeName(BiasControl::getMode())
        );
    }

    static void processCommand()
    {
        if (bufferOverflow)
        {
            Serial.println("ERROR: Invalid or oversized command.");
            return;
        }

        if (bufferIndex == 0)
            return;

        commandBuffer[bufferIndex] = '\0';

        // Commands are case-insensitive.
        for (size_t i = 0; i < bufferIndex; i++)
            commandBuffer[i] = toupper(commandBuffer[i]);

        const char *cmd = commandBuffer;
        const char *arg = nullptr;

        if (strcmp(cmd, "ENABLE") == 0)
        {
            if (enableRequestHandler != nullptr && enableRequestHandler())
                Serial.println("OPA462_ENABLED");
            else
                Serial.println(
                    "ERROR: OPA462 enable rejected "
                    "(fault active or OPA462 unavailable)."
                );
            return;
        }

        if (strcmp(cmd, "MODE PASSIVE") == 0 || strcmp(cmd, "MODE ACTIVE") == 0)
        {
            BiasControl::Mode m =
                (strcmp(cmd, "MODE ACTIVE") == 0)
                    ? BiasControl::Mode::ACTIVE
                    : BiasControl::Mode::PASSIVE;

            if (BiasControl::setMode(m))
                Serial.printf("MODE: %s\n", BiasControl::modeName(m));
            else
                Serial.println("ERROR: DAC write failed during mode change.");
            return;
        }

        if (strcmp(cmd, "TREF NOW") == 0)
        {
            if (!Thermistor::isSensorValid())
            {
                Serial.println("ERROR: TREF NOW rejected (thermistor fault).");
                return;
            }

            reportResult(
                Settings::setTRef(Thermistor::getFilteredTemperature()),
                "TREF"
            );
            return;
        }

        if ((arg = matchPrefix(cmd, "TREF ")) != nullptr)
        {
            float v;
            reportResult(parseFloat(arg, v) && Settings::setTRef(v), "TREF");
            return;
        }

        if ((arg = matchPrefix(cmd, "SET VS ")) != nullptr)
        {
            float v;
            reportResult(parseFloat(arg, v) && Settings::setThermSupply(v), "VS");
            return;
        }

        if ((arg = matchPrefix(cmd, "SET K ")) != nullptr)
        {
            float v;
            reportResult(parseFloat(arg, v) && Settings::setTempco(v), "K");
            return;
        }

        if ((arg = matchPrefix(cmd, "SET SLOPE ")) != nullptr)
        {
            float v;
            reportResult(parseFloat(arg, v) && Settings::setSlope(v), "SLOPE");
            return;
        }

        if ((arg = matchPrefix(cmd, "SET OFFSET ")) != nullptr)
        {
            float v;
            reportResult(parseFloat(arg, v) && Settings::setOffset(v), "OFFSET");
            return;
        }

        if ((arg = matchPrefix(cmd, "SET MAXCODE ")) != nullptr)
        {
            long v;
            bool ok = parseLong(arg, v) && Settings::setMaxDacCode(v);
            reportResult(ok, "MAXCODE");

            // Re-apply so a lowered ceiling takes effect immediately.
            if (ok)
                BiasControl::setSetpoint(BiasControl::getSetpoint());
            return;
        }

        if (strcmp(cmd, "DEFAULTS") == 0)
        {
            Settings::restoreDefaults();
            BiasControl::setSetpoint(BiasControl::getSetpoint());
            reportResult(true, "DEFAULTS");
            return;
        }

        if (strcmp(cmd, "GET CONFIG") == 0)
        {
            sendConfig();
            return;
        }

        handleSetpoint(cmd);
    }

    void initialize()
    {
        resetBuffer();
        enableRequestHandler = nullptr;
    }

    void update()
    {
        while (Serial.available() > 0)
        {
            char incomingCharacter = Serial.read();

            if (incomingCharacter == '\n')
            {
                processCommand();
                resetBuffer();
                continue;
            }

            if (incomingCharacter == '\r')
                continue;

            if (bufferOverflow)
                continue;

            if (bufferIndex < COMMAND_BUFFER_SIZE - 1)
                commandBuffer[bufferIndex++] = incomingCharacter;
            else
                bufferOverflow = true;
        }
    }

    static float finiteOr(float v, float fallback)
    {
        return isfinite(v) ? v : fallback;
    }

    void sendTelemetry(
        bool opaPresent,
        bool faultLatched,
        bool faultActive,
        bool opaEnabled
    )
    {
        const Settings::Values &s = Settings::get();
        const uint16_t applied = BiasControl::getAppliedCode();

        // Non-finite values are sent as -999 so the line always parses.
        Serial.printf(
            "TELEMETRY,%.3f,%.4f,%u,%u,%u,%u,%u,%s,%u,%u,%.3f,%.2f,%.1f,%.0f,%u,%u,%u,%.3f\n",
            finiteOr(Thermistor::getFilteredTemperature(), -999.0f),
            Thermistor::getTemperatureGradient(),
            Thermistor::isTemperatureCalibrated() ? 1U : 0U,
            opaPresent ? 1U : 0U,
            faultLatched ? 1U : 0U,
            faultActive ? 1U : 0U,
            opaEnabled ? 1U : 0U,
            BiasControl::modeName(BiasControl::getMode()),
            BiasControl::getSetpoint(),
            applied,
            BiasControl::getCorrectionVolts(),
            s.tRefC,
            Thermistor::getVoltage() * 1000.0f,
            finiteOr(Thermistor::getResistance(), -999.0f),
            Thermistor::isSensorValid() ? 1U : 0U,
            BiasControl::isHolding() ? 1U : 0U,
            BiasControl::isLimited() ? 1U : 0U,
            BiasControl::codeToBiasVolts(applied)
        );
    }

    void sendConfig()
    {
        const Settings::Values &s = Settings::get();

        Serial.printf(
            "CONFIG,%.4f,%.3f,%.4f,%.7f,%.4f,%u,%u,%u\n",
            s.thermSupplyV,
            s.tRefC,
            s.tempcoVPerC,
            s.slopeVPerCode,
            s.offsetV,
            s.maxDacCode,
            s.biasCalibrated ? 1U : 0U,
            s.supplyMeasured ? 1U : 0U
        );
    }

    void setEnableRequestHandler(EnableRequestHandler handler)
    {
        enableRequestHandler = handler;
    }
}
