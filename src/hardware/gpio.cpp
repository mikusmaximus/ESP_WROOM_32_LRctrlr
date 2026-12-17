#include "gpio.h"

#include "pins.h"
#include "config.h"

namespace GPIO
{
    static PrototypeMode currentMode = DEFAULT_PROTOTYPE_MODE;


    void initialize(PrototypeMode mode)
    {
        currentMode = mode;

        // Thermistor analog input
        pinMode(PIN_THERMISTOR, INPUT);

        // DAC RESET: active-low, HIGH releases reset.
        pinMode(PIN_DAC_RESET, OUTPUT);
        digitalWrite(PIN_DAC_RESET, HIGH);

        // DAC LDAC: active-low.
        // Holding LOW allows immediate DAC updates.
        pinMode(PIN_DAC_LDAC, OUTPUT);
        digitalWrite(PIN_DAC_LDAC, LOW);

        // OPA462 status input.
        // GPIO34 has no internal pull-up/down.
        pinMode(PIN_OPA462_STATUS, INPUT);

        // Do not drive OPA462 enable until its
        // electrical interface has been verified.
        pinMode(PIN_OPA462_ENABLE, INPUT);
    }


    void setPrototypeMode(PrototypeMode mode)
    {
        currentMode = mode;

        // Keep OPA462 pins undriven in both modes.
        pinMode(PIN_OPA462_STATUS, INPUT);
        pinMode(PIN_OPA462_ENABLE, INPUT);
    }


    void setOPA462Enable(bool enabled)
    {
        if (currentMode != PrototypeMode::PROTOTYPE_A)
            return;

        // Intentionally not implemented.
        // E/D polarity and electrical levels must
        // be verified before configuring this pin.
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