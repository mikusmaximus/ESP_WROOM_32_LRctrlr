#pragma once

#include <Arduino.h>

// Owns the DAC output. Two modes:
//
//  PASSIVE: the user setpoint is written to the DAC as-is; the
//           thermistor is only monitored.
//
//  ACTIVE:  the user setpoint is the DAC code that gives the desired
//           APD gain at T_ref. The output is corrected so that
//           V_bias tracks the breakdown voltage:
//             code(T) = setpoint + k * (T - T_ref) / slope
//           A setpoint of 0 always means output off (no correction).
//
// All DAC writes other than the boot-time zeroing go through here.
namespace BiasControl
{
    enum class Mode : uint8_t
    {
        PASSIVE = 0,
        ACTIVE = 1
    };

    void initialize();

    // Call regularly from the main loop (handles active-mode updates).
    void update();

    // User setpoint (DAC code at T_ref in active mode). Writes the
    // resulting output immediately. Returns false if rejected.
    bool setSetpoint(uint16_t code);

    bool setMode(Mode mode);
    Mode getMode();

    // OPA462 fault lock: forces the output to zero and rejects nonzero
    // setpoints. Releasing the lock leaves the setpoint at zero.
    void setFaultLock(bool locked);
    bool isFaultLocked();

    uint16_t getSetpoint();
    uint16_t getAppliedCode();

    // Correction currently applied, in volts and in DAC codes.
    float getCorrectionVolts();
    int32_t getCorrectionCodes();

    // True while active mode is holding output because of a sensor fault.
    bool isHolding();

    // True when the correction hit ACTIVE_MAX_CORRECTION_V or the output
    // hit the code ceiling.
    bool isLimited();

    // Estimated bias for a DAC code from the calibration line.
    float codeToBiasVolts(uint16_t code);

    const char *modeName(Mode mode);
}
