#include "dac.h"

#include <Wire.h>

#include "config.h"
#include "pins.h"

namespace DAC
{
    static bool initialized = false;

    
    bool initialize()
    {
        initialized = false;

        // Allow the DAC time to stabilize after RESET is released.
        delay(100);

        // Initialize I2C using the configured GPIO assignments.
        if (!Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL))
        {
            return false;
        }

        Wire.setClock(I2C_CLOCK_SPEED);

        // Verify that the DAC acknowledges its I2C address.
        Wire.beginTransmission(DAC_I2C_ADDRESS);

        if (Wire.endTransmission() != 0)
        {
            return false;
        }

        initialized = true;

        return true;
    }


    bool write(uint16_t code)
    {
        if (!initialized)
        {
            return false;
        }

        // Preserve the previously verified AD5693R transaction.
        // Command 0x30 writes the DAC register and input register.
        Wire.beginTransmission(DAC_I2C_ADDRESS);

        Wire.write(0x30);
        Wire.write((uint8_t)(code >> 8));
        Wire.write((uint8_t)(code & 0xFF));

        uint8_t result = Wire.endTransmission();

        return (result == 0);
    }


    float codeToVoltage(uint16_t code)
    {
        return DAC_REFERENCE_VOLTAGE *
               ((float)code / 65536.0f);
    }
}