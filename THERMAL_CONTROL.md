# Thermal compensation

## Modes

| Mode | Slider / setpoint means | Thermistor |
|---|---|---|
| **Passive** | DAC code, written directly | Monitored only |
| **Active** | DAC code that gives the desired APD gain **at T_ref** | Output corrected continuously |

Active mode output:

```
V_bias(T) = V_bias(T_ref) + k · (T − T_ref)
code(T)   = setpoint + k · (T − T_ref) / slope
```

Only the HV **slope** affects compensation; the offset is used only to display
the estimated bias. A setpoint of 0 always means output off.

Safety behaviour:
- Correction limited to ±15 V (`ACTIVE_MAX_CORRECTION_V`).
- Output never exceeds `MAXCODE` (both modes).
- Thermistor open/short or out of −30…100 °C → output **held** at the last value.
- OPA462 fault → output forced to 0, setpoint cleared (unchanged from before).
- Boots in Passive with output at 0.

## Temperature chain

`analogReadMilliVolts()` (16-sample average) → `R_th = 10k · V / (V_s − V)`
→ Steinhart–Hart (A, B, C fitted to the NCU18XH103D6SRB datasheet)
→ self-heating correction → 1 s low-pass filter (used by the control loop).

## Calibration (values are stored in ESP32 flash)

Use the GUI's Calibration panel, or the raw commands below.

1. **V_s** – probe the Rif6/FB1 node with the board running: `SET VS 3.291`
2. **HV line** – write 4–5 codes, measure the bias at the APD connector, fit
   `V_bias = slope · code + offset`: `SET SLOPE 0.0024378`, `SET OFFSET -0.12`
3. **Safety ceiling** – a code safely below breakdown: `SET MAXCODE 60000`
4. **T_ref** – at the temperature where you set the operating bias:
   `TREF NOW` (or `TREF 22.5`)
5. **k** – default 0.6 V/°C (MTAPD-06-007). Override with a measured value:
   `SET K 0.58`

`GET CONFIG` prints the stored values; `DEFAULTS` restores `config.h`.

## Serial protocol

Commands: `<code>`, `ENABLE`, `MODE PASSIVE`, `MODE ACTIVE`, `TREF NOW`,
`TREF <degC>`, `SET VS|K|SLOPE|OFFSET|MAXCODE <value>`, `DEFAULTS`,
`GET CONFIG` (case-insensitive).

Telemetry (5 Hz):

```
TELEMETRY,temp,gradient,vs_measured,opa_present,fault_latched,fault_active,
          opa_enabled,mode,setpoint,applied,correction_v,t_ref,therm_mv,
          therm_ohm,sensor_ok,holding,limited,bias_est_v
CONFIG,vs,t_ref,k,slope,offset,maxcode,bias_cal,vs_measured
```
