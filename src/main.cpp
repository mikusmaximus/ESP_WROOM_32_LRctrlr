#include <Arduino.h>
#include <Wire.h>

static constexpr uint8_t PIN_I2C_SDA   = 21;
static constexpr uint8_t PIN_I2C_SCL   = 22;
static constexpr uint8_t PIN_DAC_RESET = 16;
static constexpr uint8_t PIN_DAC_LDAC  = 17;
static constexpr uint8_t DAC_ADDRESS   = 0x4C;

bool writeDAC(uint16_t code)
{
    Wire.beginTransmission(DAC_ADDRESS);

    // Write DAC register and input register.
    Wire.write(0x30);
    Wire.write((uint8_t)(code >> 8));
    Wire.write((uint8_t)(code & 0xFF));

    uint8_t result = Wire.endTransmission();

    if (result != 0)
    {
        Serial.printf("I2C write failed: %u\n", result);
        return false;
    }

    float expectedVoltage = 2.5f * ((float)code / 65536.0f);

    Serial.printf(
        "Code: %u | Expected output: %.5f V\n",
        code,
        expectedVoltage
    );

    return true;
}

void setup()
{
    Serial.begin(115200);
    delay(500);

    Serial.println();
    Serial.println("=== AD5693R DAC OUTPUT TEST ===");

    // Release DAC reset.
    pinMode(PIN_DAC_RESET, OUTPUT);
    digitalWrite(PIN_DAC_RESET, HIGH);

    // LDAC active-low: immediate output updates.
    pinMode(PIN_DAC_LDAC, OUTPUT);
    digitalWrite(PIN_DAC_LDAC, LOW);

    delay(100);

    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
    Wire.setClock(100000);

    // Verify DAC acknowledgement.
    Wire.beginTransmission(DAC_ADDRESS);

    if (Wire.endTransmission() != 0)
    {
        Serial.println("ERROR: DAC not detected at 0x4C.");
        return;
    }

    Serial.println("DAC detected at 0x4C.");

    writeDAC(0);

    Serial.println();
    Serial.println("Enter a DAC code from 0 to 65535.");
}

void loop()
{
    if (Serial.available())
    {
        String command = Serial.readStringUntil('\n');
        command.trim();

        if (command.length() == 0)
            return;

        char *endPointer = nullptr;
        long value = strtol(command.c_str(), &endPointer, 10);

        if (endPointer == command.c_str() ||
            *endPointer != '\0' ||
            value < 0 ||
            value > 65535)
        {
            Serial.println("ERROR: Enter an integer from 0 to 65535.");
            return;
        }

        writeDAC((uint16_t)value);
    }
}