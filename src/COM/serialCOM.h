#pragma once

#include <Arduino.h>

// Newline-terminated text commands:
//   <code>             setpoint 0..65535 (DAC code; in ACTIVE mode, the
//                      code that gives the desired gain at T_ref)
//   ENABLE             enable / re-enable the OPA462
//   MODE PASSIVE       user setpoint drives the DAC directly
//   MODE ACTIVE        temperature-compensated output
//   TREF NOW           T_ref = present filtered temperature
//   TREF <degC>        set T_ref
//   SET VS <V>         divider supply measured with a probe
//   SET K <V/degC>     APD breakdown tempco
//   SET SLOPE <V/code> HV calibration slope
//   SET OFFSET <V>     HV calibration offset
//   SET MAXCODE <code> DAC ceiling (both modes)
//   DEFAULTS           restore config.h defaults
//   GET CONFIG         print CONFIG line
//
// Periodic output:
//   TELEMETRY,temp,gradient,calibrated,opa_present,fault_latched,
//             fault_active,opa_enabled,mode,setpoint,applied,
//             correction_v,t_ref,therm_mv,therm_ohm,sensor_ok,
//             holding,limited,bias_est_v
//   CONFIG,vs,t_ref,k,slope,offset,maxcode,bias_cal,vs_measured
namespace SerialProtocol
{
    using EnableRequestHandler = bool (*)();

    void initialize();
    void update();

    void sendTelemetry(
        bool opaPresent,
        bool faultLatched,
        bool faultActive,
        bool opaEnabled
    );

    void sendConfig();

    // Register the main-controller function that validates and performs
    // an explicit OPA462 enable/re-enable request.
    void setEnableRequestHandler(EnableRequestHandler handler);
}
