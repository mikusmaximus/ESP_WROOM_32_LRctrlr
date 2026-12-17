"""
Simulated ESP32 controller for GUI demo mode.

Mirrors the firmware's serial protocol and its PASSIVE/ACTIVE bias
control (src/Control/BiasControl.cpp), so the GUI can be exercised
without hardware. Exposes the small subset of the pyserial API the GUI
uses: write(), read(), in_waiting, is_open, close().
"""

import math
import time

DAC_MAX_CODE = 65535
DAC_REFERENCE_VOLTAGE = 2.5
TELEMETRY_PERIOD_S = 0.2
FILTER_TAU_S = 1.0
ACTIVE_MAX_CORRECTION_V = 15.0
ACTIVE_DEADBAND_CODES = 2


class DemoDevice:
    def __init__(self):
        self.is_open = True
        self._out = bytearray()
        self._start = time.monotonic()
        self._last_tick = self._start
        self._last_telemetry = 0.0

        # Settings (config.h defaults).
        self.vs = 3.3
        self.t_ref = 25.0
        self.k = 0.6
        self.slope = 2.5 * 64.0 / 65536.0
        self.offset = 0.0
        self.max_code = DAC_MAX_CODE
        self.bias_cal = False
        self.vs_measured = False

        # Control state.
        self.mode = "PASSIVE"
        self.setpoint = 0
        self.applied = 0
        self.correction_v = 0.0
        self.limited = False
        self.opa_enabled = False

        self.t_filtered = self._true_temperature(0.0)
        self.gradient = 0.0

        self._emit("=== ESP32 CONTROLLER (DEMO) ===")
        self._emit_config()

    # ---------------- simulated plant ----------------

    @staticmethod
    def _true_temperature(t):
        # Slow lab drift plus a warm-up bump, for illustration only.
        return 25.0 + 2.0 * math.sin(t / 30.0) + 0.4 * math.sin(t / 9.0)

    def _tick(self):
        now = time.monotonic()
        dt = now - self._last_tick
        if dt <= 0:
            return
        self._last_tick = now

        t_true = self._true_temperature(now - self._start)
        alpha = dt / (FILTER_TAU_S + dt)
        prev = self.t_filtered
        self.t_filtered += alpha * (t_true - self.t_filtered)
        self.gradient += alpha * ((self.t_filtered - prev) / dt - self.gradient)

        self._update_output(force=False)

        if now - self._last_telemetry >= TELEMETRY_PERIOD_S:
            self._last_telemetry = now
            self._emit_telemetry()

    def _target(self):
        self.limited = False
        if self.setpoint == 0:
            self.correction_v = 0.0
            return 0
        if self.mode == "PASSIVE":
            self.correction_v = 0.0
            return self._clamp(self.setpoint)
        dv = self.k * (self.t_filtered - self.t_ref)
        if abs(dv) > ACTIVE_MAX_CORRECTION_V:
            dv = math.copysign(ACTIVE_MAX_CORRECTION_V, dv)
            self.limited = True
        self.correction_v = dv
        return self._clamp(self.setpoint + round(dv / self.slope))

    def _clamp(self, code):
        if code < 0:
            return 0
        if code > self.max_code:
            self.limited = True
            return self.max_code
        return int(code)

    def _update_output(self, force):
        target = self._target()
        if force or target == 0 or abs(target - self.applied) >= ACTIVE_DEADBAND_CODES:
            self.applied = target

    # ---------------- protocol ----------------

    def _emit(self, line):
        self._out.extend((line + "\n").encode())

    def _emit_config(self):
        self._emit(
            f"CONFIG,{self.vs:.4f},{self.t_ref:.3f},{self.k:.4f},"
            f"{self.slope:.7f},{self.offset:.4f},{self.max_code},"
            f"{int(self.bias_cal)},{int(self.vs_measured)}"
        )

    def _emit_telemetry(self):
        # Approximate NTC (B = 3380 K) so the readout moves with T.
        r_th = 10000.0 * math.exp(
            3380.0 * (1.0 / (self.t_filtered + 273.15) - 1.0 / 298.15)
        )
        v_node = self.vs * r_th / (10000.0 + r_th)
        bias = self.slope * self.applied + self.offset
        self._emit(
            "TELEMETRY,"
            f"{self.t_filtered:.3f},{self.gradient:.4f},{int(self.vs_measured)},"
            f"1,0,0,{int(self.opa_enabled)},{self.mode},{self.setpoint},"
            f"{self.applied},{self.correction_v:.3f},{self.t_ref:.2f},"
            f"{v_node * 1000:.1f},{r_th:.0f},1,0,{int(self.limited)},{bias:.3f}"
        )

    def _ok(self, what):
        self._emit(f"OK: {what}")
        self._emit_config()

    def _err(self, what):
        self._emit(f"ERROR: {what} rejected (out of range).")

    def _command(self, cmd):
        cmd = cmd.strip().upper()
        if not cmd:
            return

        if cmd == "ENABLE":
            self.opa_enabled = True
            self._emit("OPA462_ENABLED")
            return
        if cmd in ("MODE PASSIVE", "MODE ACTIVE"):
            self.mode = cmd.split()[1]
            self._update_output(force=True)
            self._emit(f"MODE: {self.mode}")
            return
        if cmd == "TREF NOW":
            self.t_ref = self.t_filtered
            self._ok("TREF")
            return
        if cmd == "GET CONFIG":
            self._emit_config()
            return
        if cmd == "DEFAULTS":
            self._reset_settings()
            self._ok("DEFAULTS")
            return

        parts = cmd.split()
        try:
            if parts[0] == "TREF" and len(parts) == 2:
                self.t_ref = float(parts[1])
                return self._ok("TREF")
            if parts[0] == "SET" and len(parts) == 3:
                key, val = parts[1], parts[2]
                if key == "VS":
                    self.vs, self.vs_measured = float(val), True
                elif key == "K":
                    self.k = float(val)
                elif key == "SLOPE":
                    if float(val) <= 0:
                        return self._err(key)
                    self.slope, self.bias_cal = float(val), True
                elif key == "OFFSET":
                    self.offset = float(val)
                elif key == "MAXCODE":
                    code = int(val)
                    if not 0 <= code <= DAC_MAX_CODE:
                        return self._err(key)
                    self.max_code = code
                else:
                    return self._emit("ERROR: Enter an integer from 0 to 65535.")
                self._update_output(force=True)
                return self._ok(key)
        except ValueError:
            return self._err(parts[1] if len(parts) > 1 else parts[0])

        try:
            code = int(cmd)
        except ValueError:
            return self._emit("ERROR: Enter an integer from 0 to 65535.")
        if not 0 <= code <= DAC_MAX_CODE:
            return self._emit("ERROR: Enter an integer from 0 to 65535.")

        self.setpoint = code
        self._update_output(force=True)
        v = DAC_REFERENCE_VOLTAGE * self.applied / 65536.0
        self._emit(
            f"Code: {code} | Expected output: {v:.5f} V | "
            f"Applied: {self.applied} | Mode: {self.mode}"
        )

    def _reset_settings(self):
        self.vs, self.t_ref, self.k = 3.3, 25.0, 0.6
        self.slope, self.offset = 2.5 * 64.0 / 65536.0, 0.0
        self.max_code = DAC_MAX_CODE
        self.bias_cal = self.vs_measured = False

    # ---------------- pyserial-like API ----------------

    def write(self, data):
        for line in data.decode("ascii", errors="replace").split("\n"):
            self._command(line)
        return len(data)

    @property
    def in_waiting(self):
        self._tick()
        return len(self._out)

    def read(self, n):
        chunk = bytes(self._out[:n])
        del self._out[:n]
        return chunk

    def close(self):
        self.is_open = False
