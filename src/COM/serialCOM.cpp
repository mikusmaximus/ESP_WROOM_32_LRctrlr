#include "serialCOM.h"

#include <Arduino.h>
#include <stdlib.h>

#include "config.h"
#include "DAC/DAC.h"

namespace SerialProtocol
{
    // Maximum number of characters stored in one command.
    constexpr size_t COMMAND_BUFFER_SIZE = 24;

    static char commandBuffer[COMMAND_BUFFER_SIZE];
    static size_t bufferIndex = 0;
    static bool bufferOverflow = false;

    // Reset the parser after a complete command.
    static void resetBuffer()
    {
        bufferIndex = 0;
        bufferOverflow = false;
        commandBuffer[0] = '\0';
    }

    // Validate and execute a complete command.
    static void processCommand()
    {
        if (bufferOverflow)
        {
            Serial.println(
                "ERROR: Enter an integer from 0 to 65535."
            );

            resetBuffer();
            return;
        }

        if (bufferIndex == 0)
            return;

        commandBuffer[bufferIndex] = '\0';

        char *endPointer = nullptr;

        long value = strtol(commandBuffer, &endPointer, 10);

        // Validate the complete command.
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

        // Send the new DAC code.
        if (!DAC::write(code))
        {
            Serial.println("ERROR: DAC write failed.");

            resetBuffer();
            return;
        }

        // Calculate the nominal DAC output voltage.
        float expectedVoltage = DAC::codeToVoltage(code);

        // Preserve the response format expected by the Python GUI.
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
    }

    void update()
    {
        // Process all currently available serial characters.
        while (Serial.available() > 0)
        {
            char incomingCharacter = Serial.read();

            // A newline terminates the current command.
            if (incomingCharacter == '\n')
            {
                processCommand();
                continue;
            }

            // Ignore carriage returns for compatibility with CRLF.
            if (incomingCharacter == '\r')
                continue;

            // Once overflow occurs, discard characters until newline.
            if (bufferOverflow)
                continue;

            // Store the incoming character if space remains.
            if (bufferIndex < COMMAND_BUFFER_SIZE - 1)
            {
                commandBuffer[bufferIndex] = incomingCharacter;
                bufferIndex++;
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
        bool calibrated
    )
    {
        Serial.printf(
            "TELEMETRY,%.3f,%.3f,%u\n",
            temperature,
            gradient,
            calibrated ? 1U : 0U
        );
    }
}