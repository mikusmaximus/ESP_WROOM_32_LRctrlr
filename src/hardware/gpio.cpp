#include "gpio.h"

#include "pins.h"
#include "config.h"

namespace GPIO
{
    static PrototypeMode currentMode = DEFAULT_PROTOTYPE_MODE;

    void initialize(PrototypeMode mode)
    {
        currentMode = mode;

        pinMode(PIN_THERMISTOR, INPUT);

        // DAC RESET: active-low, HIGH releases reset.
        pinMode(PIN_DAC_RESET, OUTPUT);
        digitalWrite(PIN_DAC_RESET, HIGH);

        // DAC LDAC: active-low; LOW enables immediate updates.
        pinMode(PIN_DAC_LDAC, OUTPUT);
        digitalWrite(PIN_DAC_LDAC, LOW);

        // Status Flag is externally pulled up to 3.3 V.
        pinMode(PIN_OPA462_STATUS, INPUT);

        if (currentMode == PrototypeMode::PROTOTYPE_A)
        {
            // Preload LOW, then configure output: disabled at startup.
            digitalWrite(PIN_OPA462_ENABLE, LOW);
            pinMode(PIN_OPA462_ENABLE, OUTPUT);
        }
        else
        {
            // Prototype B has no OPA462.
            pinMode(PIN_OPA462_ENABLE, INPUT);
        }
    }

    void setPrototypeMode(PrototypeMode mode)
    {
        currentMode = mode;
        pinMode(PIN_OPA462_STATUS, INPUT);

        if (currentMode == PrototypeMode::PROTOTYPE_A)
        {
            digitalWrite(PIN_OPA462_ENABLE, LOW);
            pinMode(PIN_OPA462_ENABLE, OUTPUT);
        }
        else
        {
            pinMode(PIN_OPA462_ENABLE, INPUT);
        }
    }

    bool setOPA462Enable(bool enabled)
    {
        if (currentMode != PrototypeMode::PROTOTYPE_A)
            return false;

        // A live fault always blocks an enable request.
        if (enabled && readOPA462Status())
            return false;

        digitalWrite(
            PIN_OPA462_ENABLE,
            enabled ? HIGH : LOW
        );

        return true;
    }

    bool readOPA462Status()
    {
        if (currentMode != PrototypeMode::PROTOTYPE_A)
            return false;

        // Status Flag is active LOW.
        return digitalRead(PIN_OPA462_STATUS) == LOW;
    }

    uint16_t readThermistorADC()
    {
        return analogRead(PIN_THERMISTOR);
    }
}
