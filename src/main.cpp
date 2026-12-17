#include <Arduino.h>

#include "config.h"
#include "hardware/gpio.h"
#include "DAC/DAC.h"
#include "COM/serialCOM.h"
#include "ADCTherm/ADCTherm.h"

// CONTROL LOOP
static uint32_t lastControlLoopTime = 0;

void controlLoop()
{
    // Acquire a new thermistor measurement.
    Thermistor::update();

    // Future control-loop operations:
    // - Temperature compensation
    // - OPA462 status monitoring
    // - Additional system monitoring
}

// TELEMETRY CONFIGURATION
constexpr uint32_t TELEMETRY_PERIOD_MS = 200;

static uint32_t lastTelemetryTime = 0;

// SYSTEM INITIALIZATION
void setup()
{
    Serial.begin(SERIAL_BAUD_RATE);
    delay(500);

    Serial.println();
    Serial.println("=== ESP32 CONTROLLER ===");

    GPIO::initialize(DEFAULT_PROTOTYPE_MODE);

    Thermistor::initialize();

    if (!DAC::initialize())
    {
        Serial.println("ERROR: DAC initialization failed.");
        Serial.println("Controller halted.");

        while (true)
            delay(1000);
    }

    Serial.println("DAC detected at 0x4C.");

    if (!DAC::write(0))
    {
        Serial.println("ERROR: Failed to initialize DAC output.");
        Serial.println("Controller halted.");

        while (true)
            delay(1000);
    }

    Serial.println("DAC initialized. Output set to 0 V.");

    SerialProtocol::initialize();

    uint32_t currentTime = millis();

    lastControlLoopTime = currentTime;
    lastTelemetryTime = currentTime;

    Serial.println();
    Serial.println("Enter a DAC code from 0 to 65535.");
}

// MAIN LOOP
void loop()
{
    // Process serial communication continuously.
    SerialProtocol::update();

    uint32_t currentTime = millis();

    // Execute the control loop every 10 ms.
    if (currentTime - lastControlLoopTime >= CONTROL_LOOP_PERIOD_MS)
    {
        lastControlLoopTime = currentTime;

        controlLoop();
    }

    // Transmit telemetry every 200 ms (5 Hz).
    if (currentTime - lastTelemetryTime >= TELEMETRY_PERIOD_MS)
    {
        lastTelemetryTime = currentTime;

        SerialProtocol::sendTelemetry(
            Thermistor::getTemperatureEstimate(),
            Thermistor::getTemperatureGradient(),
            Thermistor::isTemperatureCalibrated()
        );
    }
}