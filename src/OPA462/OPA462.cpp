#include "OPA462.h"

#include <soc/gpio_reg.h>
#include <soc/soc.h>

#include "config.h"
#include "pins.h"
#include "Control/BiasControl.h"

namespace OPA462
{
    // GPIO34 is an input-only pin in the GPIO_IN1 register (pins 32-39);
    // GPIO25 is an output in the low (0-31) output register.
    static_assert(PIN_OPA462_STATUS >= 32 && PIN_OPA462_STATUS <= 39,
                  "ISR reads Status Flag from GPIO_IN1_REG");
    static_assert(PIN_OPA462_ENABLE < 32,
                  "ISR clears E/D through GPIO_OUT_W1TC_REG");

    static constexpr uint32_t STATUS_MASK = 1UL << (PIN_OPA462_STATUS - 32);
    static constexpr uint32_t ENABLE_MASK = 1UL << PIN_OPA462_ENABLE;

    // Shared with the ISR.
    static volatile bool faultPending = false;
    static volatile uint32_t faultCount = 0;

    static bool present = false;
    static bool enabled = false;
    static bool locked = false;
    static bool releaseTiming = false;
    static uint32_t releaseStartMs = 0;

    // Register access only: safe while flash cache is disabled
    // (e.g. during NVS writes), so the ISR can live in IRAM.
    static inline bool IRAM_ATTR flagAssertedFast()
    {
        return (REG_READ(GPIO_IN1_REG) & STATUS_MASK) == 0;
    }

    static inline void IRAM_ATTR driveEnableLowFast()
    {
        REG_WRITE(GPIO_OUT_W1TC_REG, ENABLE_MASK);
    }

    static void IRAM_ATTR statusFlagISR()
    {
        if (flagAssertedFast())
        {
            // Hardware-speed response: disable the amplifier first.
            driveEnableLowFast();
            faultPending = true;
            faultCount = faultCount + 1;
        }
    }

    static bool flagAsserted()
    {
        return digitalRead(PIN_OPA462_STATUS) == LOW;
    }

    void disable()
    {
        if (!present)
            return;

        digitalWrite(PIN_OPA462_ENABLE, LOW);
        enabled = false;
    }

    static void engageLock()
    {
        disable();
        releaseTiming = false;

        if (locked)
            return;

        locked = true;

        // Zeros the DAC, clears the setpoint and rejects nonzero setpoints.
        BiasControl::setFaultLock(true);

        Serial.println();
        Serial.println("================================");
        Serial.println("OPA462 FAULT DETECTED!");
        Serial.println("OPA462 disabled (E/D LOW).");
        Serial.println("DAC output forced to zero.");
        Serial.println("User control locked until Status Flag releases.");
        Serial.println("================================");
    }

    static void releaseLock()
    {
        locked = false;
        releaseTiming = false;

        // Setpoint stays at zero; amplifier stays disabled until ENABLE.
        BiasControl::setFaultLock(false);

        Serial.println("OPA462_FAULT_CLEARED");
        Serial.println(
            "Status Flag released. User control unlocked; "
            "send ENABLE to re-enable the OPA462."
        );
    }

    void initialize(bool isPresent)
    {
        present = isPresent;
        enabled = false;
        locked = false;
        releaseTiming = false;
        faultPending = false;
        faultCount = 0;

        if (!present)
            return;

        // Preload LOW, then make it an output: disabled at startup.
        digitalWrite(PIN_OPA462_ENABLE, LOW);
        pinMode(PIN_OPA462_ENABLE, OUTPUT);

        // GPIO34 has no internal pull resistors; the board pulls it up.
        pinMode(PIN_OPA462_STATUS, INPUT);

        attachInterrupt(
            digitalPinToInterrupt(PIN_OPA462_STATUS),
            statusFlagISR,
            FALLING
        );

        // A fault already present at boot produces no edge.
        if (flagAsserted())
        {
            faultPending = true;
            faultCount = faultCount + 1;
        }
    }

    void service()
    {
        if (!present)
            return;

        bool pending;

        noInterrupts();
        pending = faultPending;
        faultPending = false;
        interrupts();

        // Level check as well as the edge, so a missed edge still
        // results in a lock.
        bool asserted = flagAsserted();

        if (pending || asserted)
        {
            engageLock();

            if (asserted)
                return;
        }

        if (!locked)
            return;

        // Flag is HIGH: keep enforcing the disabled state and wait for it
        // to stay HIGH long enough before unlocking.
        disable();

        uint32_t now = millis();

        if (!releaseTiming)
        {
            releaseTiming = true;
            releaseStartMs = now;
            return;
        }

        if (now - releaseStartMs >= OPA462_RELEASE_DEBOUNCE_MS)
            releaseLock();
    }

    bool requestEnable()
    {
        if (!present || locked || flagAsserted())
            return false;

        digitalWrite(PIN_OPA462_ENABLE, HIGH);
        enabled = true;

        // Catch a fault that appears as the amplifier turns on.
        delayMicroseconds(OPA462_ENABLE_CHECK_US);

        if (flagAsserted())
        {
            faultPending = true;
            service();
            return false;
        }

        return true;
    }

    bool isPresent()
    {
        return present;
    }

    bool isEnabled()
    {
        // The ISR may have pulled E/D low since the last service().
        return present && enabled && !faultPending && !flagAsserted();
    }

    bool isFaultActive()
    {
        return present && flagAsserted();
    }

    bool isLocked()
    {
        return present && locked;
    }

    uint32_t getFaultCount()
    {
        return faultCount;
    }
}
