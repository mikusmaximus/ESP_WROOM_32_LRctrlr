#pragma once

#include <Arduino.h>

// OPA462 fault protection (Prototype A).
//
// Status Flag (GPIO34) is active LOW and externally pulled up.
// On a falling edge the ISR immediately drives E/D (GPIO25) LOW,
// disabling the amplifier. The main loop then zeros the DAC and locks
// user control (via BiasControl's fault lock).
//
// The lock is released only once the Status Flag has been back HIGH for
// OPA462_RELEASE_DEBOUNCE_MS. The amplifier stays disabled until the user
// sends ENABLE, so a persisting fault cannot cycle on and off by itself.
namespace OPA462
{
    // Status Flag must stay HIGH this long before user control unlocks.
    constexpr uint32_t OPA462_RELEASE_DEBOUNCE_MS = 50;

    // Delay after driving E/D HIGH before re-checking the Status Flag.
    constexpr uint32_t OPA462_ENABLE_CHECK_US = 200;

    // Configure pins and attach the Status Flag interrupt.
    // With present == false the module is inert (Prototype B).
    void initialize(bool present);

    // Call at the top of every loop() iteration. Performs the parts of
    // the fault response that cannot run in the ISR (DAC zeroing over
    // I2C, locking, messages) and releases the lock when the flag clears.
    void service();

    // Explicit user request to enable/re-enable the amplifier.
    // Rejected while the flag is asserted or the lock is still held.
    bool requestEnable();

    // Drive E/D LOW.
    void disable();

    bool isPresent();
    bool isEnabled();

    // Status Flag currently asserted (pin LOW).
    bool isFaultActive();

    // User control locked because of a fault.
    bool isLocked();

    // Number of fault events since boot.
    uint32_t getFaultCount();
}
