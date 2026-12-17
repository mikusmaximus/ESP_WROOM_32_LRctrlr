#pragma once

#include <Arduino.h>

// --------------------------------------------------
// USB SERIAL CONFIGURATION
// --------------------------------------------------

constexpr uint32_t SERIAL_BAUD_RATE = 115200;


// --------------------------------------------------
// I2C CONFIGURATION
// --------------------------------------------------

constexpr uint32_t I2C_CLOCK_SPEED = 100000;


// --------------------------------------------------
// DAC CONFIGURATION
// --------------------------------------------------

constexpr uint8_t DAC_I2C_ADDRESS = 0x4C;
constexpr float DAC_REFERENCE_VOLTAGE = 2.5f;
constexpr uint16_t DAC_MAX_CODE = 65535;


// --------------------------------------------------
// ADC CONFIGURATION
// --------------------------------------------------

constexpr uint8_t ADC_RESOLUTION_BITS = 12;
constexpr uint16_t ADC_MAX_COUNTS = 4095;


// --------------------------------------------------
// SYSTEM CONFIGURATION
// --------------------------------------------------

enum class PrototypeMode
{
    PROTOTYPE_A,
    PROTOTYPE_B
};

// Safe default: Prototype B does not use the OPA462.
constexpr PrototypeMode DEFAULT_PROTOTYPE_MODE =
    PrototypeMode::PROTOTYPE_B;


// --------------------------------------------------
// CONTROL LOOP CONFIGURATION
// --------------------------------------------------

constexpr uint32_t CONTROL_LOOP_PERIOD_MS = 10;