#include <Arduino.h>

#include "config.h"
#include "hardware/gpio.h"
#include "DAC/DAC.h"
#include "COM/serialCOM.h"
#include "ADCTherm/ADCTherm.h"
#include "Control/BiasControl.h"
#include "Settings/Settings.h"
#include "OPA462/OPA462.h"

// CONTROL LOOP
static uint32_t lastControlLoopTime = 0;

void controlLoop()
{
    Thermistor::update();

    // Temperature compensation (no-op in PASSIVE mode).
    BiasControl::update();
}

// TELEMETRY CONFIGURATION
constexpr uint32_t TELEMETRY_PERIOD_MS = 200;
static uint32_t lastTelemetryTime = 0;

// OPA462 PRESENCE
static constexpr bool OPA462_PRESENT =
    (DEFAULT_PROTOTYPE_MODE == PrototypeMode::PROTOTYPE_A);

// SYSTEM INITIALIZATION
void setup()
{
    Serial.begin(SERIAL_BAUD_RATE);
    delay(500);

    Serial.println();
    Serial.println("=== ESP32 CONTROLLER ===");

    GPIO::initialize(DEFAULT_PROTOTYPE_MODE);
    Settings::initialize();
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

    // Boots in PASSIVE mode with a zero setpoint.
    BiasControl::initialize();

    // Attaches the Status Flag interrupt (Prototype A only).
    OPA462::initialize(OPA462_PRESENT);

    SerialProtocol::initialize();
    SerialProtocol::setEnableRequestHandler(OPA462::requestEnable);

    uint32_t currentTime = millis();
    lastControlLoopTime = currentTime;
    lastTelemetryTime = currentTime;

    // Handle a fault that is already present at startup.
    OPA462::service();

    Serial.println();
    Serial.println("Enter a DAC code from 0 to 65535.");
    Serial.println("Send ENABLE to enable/re-enable the OPA462.");
    Serial.println("Send MODE ACTIVE / MODE PASSIVE to select control mode.");
    SerialProtocol::sendConfig();
}

// MAIN LOOP
void loop()
{
    // Complete any fault response (DAC zero, lock) before user commands.
    OPA462::service();

    SerialProtocol::update();

    uint32_t currentTime = millis();

    if (currentTime - lastControlLoopTime >= CONTROL_LOOP_PERIOD_MS)
    {
        lastControlLoopTime = currentTime;
        controlLoop();

        // Re-check after the control loop's DAC writes.
        OPA462::service();
    }

    if (currentTime - lastTelemetryTime >= TELEMETRY_PERIOD_MS)
    {
        lastTelemetryTime = currentTime;

        SerialProtocol::sendTelemetry(
            OPA462::isPresent(),
            OPA462::isLocked(),
            OPA462::isFaultActive(),
            OPA462::isEnabled()
        );
    }
}
