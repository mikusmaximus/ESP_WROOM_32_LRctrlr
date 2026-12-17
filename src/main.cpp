#include <Arduino.h>

#include "config.h"
#include "hardware/gpio.h"
#include "DAC/DAC.h"

// --------------------------------------------------
// SYSTEM INITIALIZATION
// --------------------------------------------------

void setup()
{
    // Initialize USB serial.
    Serial.begin(SERIAL_BAUD_RATE);
    delay(500);

    Serial.println();
    Serial.println("=== ESP32 CONTROLLER ===");

    // Initialize GPIO using the configured prototype.
    GPIO::initialize(DEFAULT_PROTOTYPE_MODE);

    // Initialize and verify DAC communication.
    if (!DAC::initialize())
    {
        Serial.println("ERROR: DAC initialization failed.");
        Serial.println("Controller halted.");

        while (true)
        {
            delay(1000);
        }
    }

    Serial.println("DAC detected at 0x4C.");

    // Establish a safe initial DAC output.
    if (!DAC::write(0))
    {
        Serial.println("ERROR: Failed to initialize DAC output.");
        Serial.println("Controller halted.");

        while (true)
        {
            delay(1000);
        }
    }

    Serial.println("DAC initialized. Output set to 0 V.");
    Serial.println();
    Serial.println("Enter a DAC code from 0 to 65535.");
}


// --------------------------------------------------
// SERIAL COMMAND PROCESSING
// --------------------------------------------------

void loop()
{
    if (!Serial.available())
        return;

    String command = Serial.readStringUntil('\n');
    command.trim();

    if (command.length() == 0)
        return;

    char *endPointer = nullptr;

    long value = strtol(command.c_str(), &endPointer, 10);

    // Validate the received DAC code.
    if (endPointer == command.c_str() ||
        *endPointer != '\0' ||
        value < 0 ||
        value > DAC_MAX_CODE)
    {
        Serial.println(
            "ERROR: Enter an integer from 0 to 65535."
        );

        return;
    }

    uint16_t code = static_cast<uint16_t>(value);

    // Write the DAC.
    if (!DAC::write(code))
    {
        Serial.println("ERROR: DAC write failed.");
        return;
    }

    // Calculate nominal output voltage.
    float expectedVoltage = DAC::codeToVoltage(code);

    // Preserve the existing Python GUI response format.
    Serial.printf(
        "Code: %u | Expected output: %.5f V\n",
        code,
        expectedVoltage
    );
}