#include "serialCOM.h"

#include <Arduino.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "DAC/DAC.h"

namespace SerialProtocol
{
    constexpr size_t COMMAND_BUFFER_SIZE = 24;

    static char commandBuffer[COMMAND_BUFFER_SIZE];
    static size_t bufferIndex = 0;
    static bool bufferOverflow = false;

    static bool dacFaultLocked = false;
    static EnableRequestHandler enableRequestHandler = nullptr;

    static void resetBuffer()
    {
        bufferIndex = 0;
        bufferOverflow = false;
        commandBuffer[0] = '\0';
    }

    static void processCommand()
    {
        if (bufferOverflow)
        {
            Serial.println("ERROR: Invalid or oversized command.");
            resetBuffer();
            return;
        }

        if (bufferIndex == 0)
            return;

        commandBuffer[bufferIndex] = '\0';

        // Explicit user request to enable/re-enable the OPA462.
        if (strcmp(commandBuffer, "ENABLE") == 0)
        {
            if (enableRequestHandler != nullptr &&
                enableRequestHandler())
            {
                Serial.println("OPA462_ENABLED");
            }
            else
            {
                Serial.println(
                    "ERROR: OPA462 enable rejected "
                    "(fault active or OPA462 unavailable)."
                );
            }

            resetBuffer();
            return;
        }

        char *endPointer = nullptr;
        long value = strtol(commandBuffer, &endPointer, 10);

        if (endPointer == commandBuffer ||
            *endPointer != '\0' ||
            value < 0 ||
            value > DAC_MAX_CODE)
        {
            Serial.println(
                "ERROR: Enter an integer from 0 to 65535."
            );

            resetBuffer();
            return;
        }

        uint16_t code = static_cast<uint16_t>(value);

        if (dacFaultLocked && code != 0)
        {
            Serial.println(
                "ERROR: DAC locked due to OPA462 fault."
            );

            resetBuffer();
            return;
        }

        if (!DAC::write(code))
        {
            Serial.println("ERROR: DAC write failed.");
            resetBuffer();
            return;
        }

        float expectedVoltage = DAC::codeToVoltage(code);

        Serial.printf(
            "Code: %u | Expected output: %.5f V\n",
            code,
            expectedVoltage
        );

        resetBuffer();
    }

    void initialize()
    {
        resetBuffer();
        dacFaultLocked = false;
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
                continue;
            }

            if (incomingCharacter == '\r')
                continue;

            if (bufferOverflow)
                continue;

            if (bufferIndex < COMMAND_BUFFER_SIZE - 1)
            {
                commandBuffer[bufferIndex++] = incomingCharacter;
            }
            else
            {
                bufferOverflow = true;
            }
        }
    }

    void sendTelemetry(
        float temperature,
        float gradient,
        bool calibrated,
        bool opaPresent,
        bool faultLatched,
        bool faultActive,
        bool opaEnabled
    )
    {
        // Eight comma-separated fields, consumed by the Python GUI.
        Serial.printf(
            "TELEMETRY,%.3f,%.3f,%u,%u,%u,%u,%u\n",
            temperature,
            gradient,
            calibrated ? 1U : 0U,
            opaPresent ? 1U : 0U,
            faultLatched ? 1U : 0U,
            faultActive ? 1U : 0U,
            opaEnabled ? 1U : 0U
        );
    }

    void setDACFaultLock(bool locked)
    {
        dacFaultLocked = locked;
    }

    void setEnableRequestHandler(EnableRequestHandler handler)
    {
        enableRequestHandler = handler;
    }
}
