#pragma once

#include <Arduino.h>
#include "config.h"

namespace GPIO
{
    void initialize(PrototypeMode mode);

    void setPrototypeMode(PrototypeMode mode);

    // Returns true if the requested state was applied.
    // HIGH enables the OPA462; LOW disables it.
    bool setOPA462Enable(bool enabled);

    // Returns true when the active-LOW fault flag is asserted.
    bool readOPA462Status();

    uint16_t readThermistorADC();
}
