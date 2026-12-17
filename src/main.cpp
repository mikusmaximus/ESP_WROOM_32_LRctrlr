#include <Arduino.h>

#include "config.h"
#include "hardware/GPIO.h"
#include "DAC/DAC.h"
#include "COM/serialCOM.h"

// CONTROL LOOP TIMING
static uint32_t lastControlLoopTime = 0;

// Future periodic control tasks will go here.
void controlLoop()
{
    // Placeholder for:
    // - Thermistor acquisition and temperature processing
    // - OPA462 status monitoring
    // - OPA462 enable control
    // - Future regulation and safety logic
}

// SYSTEM INITIALIZATION
void setup()
{
    Serial.begin(SERIAL_BAUD_RATE);
    delay(500);

    Serial.println();
    Serial.println("=== ESP32 CONTROLLER ===");

    // Initialize GPIO.
    GPIO::initialize(DEFAULT_PROTOTYPE_MODE);

    // Initialize the DAC and verify I2C communication.
    if (!DAC::initialize())
    {
        Serial.println("ERROR: DAC initialization failed.");
        Serial.println("Controller halted.");

        while (true)
            delay(1000);
    }

    Serial.println("DAC detected at 0x4C.");

    // Initialize the DAC output to zero.
    if (!DAC::write(0))
    {
        Serial.println("ERROR: Failed to initialize DAC output.");
        Serial.println("Controller halted.");

        while (true)
            delay(1000);
    }

    Serial.println("DAC initialized. Output set to 0 V.");

    // Initialize the serial command parser.
    SerialProtocol::initialize();

    Serial.println();
    Serial.println("Enter a DAC code from 0 to 65535.");

    // Start the periodic control-loop schedule.
    lastControlLoopTime = millis();
}

// MAIN EXECUTION LOOP
void loop()
{
    // Service serial communication continuously.
    SerialProtocol::update();

    // Execute periodic control tasks every 10 ms.
    uint32_t currentTime = millis();

    if (currentTime - lastControlLoopTime >= CONTROL_LOOP_PERIOD_MS)
    {
        lastControlLoopTime = currentTime;

        controlLoop();
    }
}