#pragma once

#include <Arduino.h>

namespace DAC
{
    // Initialize I2C and verify communication with the DAC.
    bool initialize();

    // Write a 16-bit DAC code.
    // Returns true if the I2C transaction succeeds.
    bool write(uint16_t code);

    // Calculate the nominal output voltage for a DAC code.
    float codeToVoltage(uint16_t code);
}