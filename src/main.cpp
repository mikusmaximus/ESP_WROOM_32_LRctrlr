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
    Thermistor::update();

    // Future control-loop operations:
    // - Temperature compensation
    // - Additional system monitoring
}

// TELEMETRY CONFIGURATION
constexpr uint32_t TELEMETRY_PERIOD_MS = 200;
static uint32_t lastTelemetryTime = 0;

// OPA462 STATE
static constexpr bool OPA462_PRESENT =
    (DEFAULT_PROTOTYPE_MODE == PrototypeMode::PROTOTYPE_A);

static bool opaFaultLatched = false;
static bool opaEnabled = false;

// Forward declarations.
static void serviceOPA462Fault();
static bool requestOPA462Enable();

// Handle a serial ENABLE command.
// A latched fault is cleared only by this explicit user request,
// and only after the physical status flag is inactive.
static bool requestOPA462Enable()
{
    if (!OPA462_PRESENT)
        return false;

    if (GPIO::readOPA462Status())
        return false;

    // GPIO performs its own status check immediately before driving HIGH.
    if (!GPIO::setOPA462Enable(true))
        return false;

    // Check again after the enable request to catch a fault that appeared
    // during the operation. The regular fault service also checks every loop.
    if (GPIO::readOPA462Status())
    {
        GPIO::setOPA462Enable(false);
        opaEnabled = false;
        opaFaultLatched = true;
        SerialProtocol::setDACFaultLock(true);
        DAC::write(0);
        return false;
    }

    opaFaultLatched = false;
    opaEnabled = true;

    // Releasing the DAC lock does not restore the previous setpoint.
    // DAC remains at zero until the user sends a new code.
    SerialProtocol::setDACFaultLock(false);

    return true;
}

// FAULT HANDLING
static void serviceOPA462Fault()
{
    if (!OPA462_PRESENT)
        return;

    if (!GPIO::readOPA462Status())
        return;

    if (!opaFaultLatched)
    {
        // Latch first so subsequent serial commands are rejected.
        opaFaultLatched = true;
        SerialProtocol::setDACFaultLock(true);

        // Disable the amplifier and force the DAC to zero.
        GPIO::setOPA462Enable(false);
        opaEnabled = false;

        if (!DAC::write(0))
        {
            Serial.println(
                "CRITICAL ERROR: DAC failed to zero during OPA462 fault."
            );
        }

        Serial.println();
        Serial.println("================================");
        Serial.println("OPA462 FAULT DETECTED!");
        Serial.println("OPA462 disabled.");
        Serial.println("DAC setpoint forced to zero.");
        Serial.println("Fault is latched.");
        Serial.println("================================");
    }
    else
    {
        // Continue enforcing the disabled state while the fault is active.
        GPIO::setOPA462Enable(false);
        opaEnabled = false;
    }
}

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
    SerialProtocol::setEnableRequestHandler(requestOPA462Enable);

    uint32_t currentTime = millis();
    lastControlLoopTime = currentTime;
    lastTelemetryTime = currentTime;

    // Detect a fault that is already present at startup.
    serviceOPA462Fault();

    Serial.println();
    Serial.println("Enter a DAC code from 0 to 65535.");
    Serial.println("Send ENABLE to enable/re-enable the OPA462.");
}

// MAIN LOOP
void loop()
{
    // Check fault before processing any user command.
    serviceOPA462Fault();

    SerialProtocol::update();

    uint32_t currentTime = millis();

    if (currentTime - lastControlLoopTime >= CONTROL_LOOP_PERIOD_MS)
    {
        lastControlLoopTime = currentTime;
        controlLoop();
    }

    if (currentTime - lastTelemetryTime >= TELEMETRY_PERIOD_MS)
    {
        lastTelemetryTime = currentTime;

        bool faultActive =
            OPA462_PRESENT && GPIO::readOPA462Status();

        SerialProtocol::sendTelemetry(
            Thermistor::getTemperatureEstimate(),
            Thermistor::getTemperatureGradient(),
            Thermistor::isTemperatureCalibrated(),
            OPA462_PRESENT,
            opaFaultLatched,
            faultActive,
            opaEnabled
        );
    }
}
