#pragma once

#include <Arduino.h>
#include "../../include/config.h"

namespace GPIO
{
    void initialize(PrototypeMode mode);

    void setPrototypeMode(PrototypeMode mode);

    void setOPA462Enable(bool enabled);

    bool readOPA462Status();

    uint16_t readThermistorADC();
}