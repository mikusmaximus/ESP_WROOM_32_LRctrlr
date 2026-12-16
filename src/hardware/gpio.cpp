#include "gpio.h"

#include "../../include/pins.h"

namespace GPIO
{
    static PrototypeMode currentMode = DEFAULT_PROTOTYPE_MODE;


    void initialize(PrototypeMode mode)
    {
        currentMode = mode;

        // Analog input
        pinMode(PIN_THERMISTOR, INPUT);

        // DAC control pins
        // RESET is active-low: HIGH is the inactive state.
        pinMode(PIN_DAC_RESET, OUTPUT);
        digitalWrite(PIN_DAC_RESET, HIGH);

        // LDAC is active-low: HIGH is the inactive state.
        pinMode(PIN_DAC_LDAC, OUTPUT);
        digitalWrite(PIN_DAC_LDAC, HIGH);

        // OPA462 interface
        // GPIO34 is input-only and has no internal pull-up/down.
        // The external circuit must establish its logic level.
        pinMode(PIN_OPA462_STATUS, INPUT);

        // Do not drive the OPA462 enable pin unless Prototype A
        // is selected and its electrical interface is verified.
        if (currentMode == PrototypeMode::PROTOTYPE_A)
        {
            pinMode(PIN_OPA462_ENABLE, INPUT);
        }
    }


    void setPrototypeMode(PrototypeMode mode)
    {
        currentMode = mode;

        if (currentMode == PrototypeMode::PROTOTYPE_A)
        {
            pinMode(PIN_OPA462_STATUS, INPUT);
            pinMode(PIN_OPA462_ENABLE, INPUT);
        }
        else
        {
            // Do not use the OPA462 interface in Prototype B.
            pinMode(PIN_OPA462_ENABLE, INPUT);
            pinMode(PIN_OPA462_STATUS, INPUT);
        }
    }


    void setOPA462Enable(bool enabled)
    {
        if (currentMode != PrototypeMode::PROTOTYPE_A)
            return;

        // Intentionally not implemented yet.
        //
        // We need to verify the actual E/D interface polarity,
        // voltage levels, and reference before driving this pin.
        (void)enabled;
    }


    bool readOPA462Status()
    {
        if (currentMode != PrototypeMode::PROTOTYPE_A)
            return false;

        return digitalRead(PIN_OPA462_STATUS);
    }


    uint16_t readThermistorADC()
    {
        return analogRead(PIN_THERMISTOR);
    }
}