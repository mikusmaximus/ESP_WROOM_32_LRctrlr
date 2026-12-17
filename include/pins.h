
#pragma once

#include <Arduino.h>

// --------------------------------------------------
// I2C INTERFACE
// --------------------------------------------------

constexpr uint8_t PIN_I2C_SDA = 21;
constexpr uint8_t PIN_I2C_SCL = 22;


// --------------------------------------------------
// ANALOG INPUTS
// --------------------------------------------------

constexpr uint8_t PIN_THERMISTOR = 4;


// --------------------------------------------------
// OPA462 INTERFACE
// --------------------------------------------------

constexpr uint8_t PIN_OPA462_STATUS = 34;
constexpr uint8_t PIN_OPA462_ENABLE = 25;


// --------------------------------------------------
// DAC CONTROL
// --------------------------------------------------

constexpr uint8_t PIN_DAC_LDAC = 17;
constexpr uint8_t PIN_DAC_RESET = 16;
