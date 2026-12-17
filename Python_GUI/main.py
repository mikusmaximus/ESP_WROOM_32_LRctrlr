import sys
import re
import math
import time
import serial
import serial.tools.list_ports

from PySide6.QtCore import Qt, QTimer
from PySide6.QtWidgets import (
    QApplication,
    QCheckBox,
    QComboBox,
    QGroupBox,
    QHBoxLayout,
    QLabel,
    QMainWindow,
    QPushButton,
    QPlainTextEdit,
    QSlider,
    QVBoxLayout,
    QWidget,
    QSizePolicy,
)

BAUD_RATE = 115200
DAC_MAX_CODE = 65535
DAC_REFERENCE_VOLTAGE = 2.5

# GUI telemetry supervision.
TELEMETRY_TIMEOUT_SECONDS = 1.5
TELEMETRY_DEMO_INTERVAL_MS = 200


def code_to_voltage(code):
    """Calculate the nominal DAC output for a 16-bit DAC code."""
    return DAC_REFERENCE_VOLTAGE * code / 65536.0


class ControllerGUI(QMainWindow):
    def __init__(self):
        super().__init__()

        self.setWindowTitle("ESP32 Controller")
        self.setMinimumSize(700, 650)

        self.serial_port = None
        self.rx_buffer = bytearray()
        self.demo_mode = False

        self.last_telemetry_time = None
        self.demo_start_time = None
        self.last_demo_telemetry_time = 0.0

        self.opa_present = False
        self.opa_fault_latched = False
        self.opa_fault_active = False
        self.opa_enabled = False
        self.demo_opa_enabled = False

        self.build_interface()
        self.refresh_ports()
        self.update_setpoint_display()
        self.reset_telemetry_display()

        self.serial_timer = QTimer(self)
        self.serial_timer.timeout.connect(self.read_serial)
        self.serial_timer.start(30)

    def build_interface(self):
        central = QWidget()
        self.setCentralWidget(central)

        main_layout = QVBoxLayout(central)
        main_layout.setSpacing(12)

        title = QLabel("ESP32 Controller")
        title.setStyleSheet("font-size: 26px; font-weight: bold;")

        subtitle = QLabel("USB Serial Control Interface")
        subtitle.setStyleSheet("color: gray;")

        main_layout.addWidget(title)
        main_layout.addWidget(subtitle)

        # -------------------------------------------------
        # SERIAL CONNECTION
        # -------------------------------------------------

        connection_box = QGroupBox("Serial Connection")
        connection_layout = QVBoxLayout(connection_box)

        port_layout = QHBoxLayout()

        self.port_selector = QComboBox()

        self.refresh_button = QPushButton("Refresh")
        self.refresh_button.clicked.connect(self.refresh_ports)

        self.connect_button = QPushButton("Connect")
        self.connect_button.clicked.connect(self.toggle_connection)

        self.connection_status = QLabel("Disconnected")
        self.connection_status.setStyleSheet(
            "color: red; font-weight: bold;"
        )

        port_layout.addWidget(QLabel("COM Port:"))
        port_layout.addWidget(self.port_selector)
        port_layout.addWidget(self.refresh_button)
        port_layout.addWidget(self.connect_button)
        port_layout.addWidget(self.connection_status)

        self.demo_checkbox = QCheckBox("Demo mode (no ESP32 required)")
        self.demo_checkbox.stateChanged.connect(
            self.demo_mode_changed
        )

        connection_layout.addLayout(port_layout)
        connection_layout.addWidget(self.demo_checkbox)

        main_layout.addWidget(connection_box)

        # -------------------------------------------------
        # DAC SETPOINT CONTROL
        # -------------------------------------------------

        dac_box = QGroupBox("DAC Voltage Setpoint")
        dac_box.setMinimumHeight(210)
        dac_layout = QVBoxLayout(dac_box)

        self.voltage_display = QLabel("0.00000 V")
        self.voltage_display.setAlignment(Qt.AlignCenter)
        self.voltage_display.setStyleSheet(
            "font-size: 36px; font-weight: bold;"
        )
        self.voltage_display.setMinimumHeight(65)
        self.voltage_display.setSizePolicy(
            QSizePolicy.Policy.Expanding,
            QSizePolicy.Policy.Preferred
        )

        self.code_display = QLabel("DAC code: 0")
        self.code_display.setAlignment(Qt.AlignCenter)

        self.setpoint_slider = QSlider(Qt.Horizontal)
        self.setpoint_slider.setMinimum(0)
        self.setpoint_slider.setMaximum(DAC_MAX_CODE)

        # One code per arrow-key press.
        self.setpoint_slider.setSingleStep(1)

        # Five codes per Page Up / Page Down press.
        self.setpoint_slider.setPageStep(5)

        self.setpoint_slider.setTickPosition(
            QSlider.TickPosition.NoTicks
        )

        self.setpoint_slider.valueChanged.connect(
            self.update_setpoint_display
        )

        slider_labels = QHBoxLayout()
        slider_labels.addWidget(QLabel("0.00000 V"))
        slider_labels.addStretch()
        slider_labels.addWidget(QLabel("2.50000 V"))

        self.upload_button = QPushButton("Upload Setpoint")
        self.upload_button.setMinimumHeight(40)
        self.upload_button.setEnabled(False)
        self.upload_button.clicked.connect(
            self.send_dac_command
        )

        dac_layout.addWidget(
            QLabel("Selected voltage setpoint:")
        )
        dac_layout.addWidget(self.voltage_display)
        dac_layout.addWidget(self.code_display)
        dac_layout.addSpacing(10)
        dac_layout.addWidget(self.setpoint_slider)
        dac_layout.addLayout(slider_labels)
        dac_layout.addSpacing(10)
        dac_layout.addWidget(self.upload_button)

        main_layout.addWidget(dac_box)

        # -------------------------------------------------
        # OPA462 FAULT PROTECTION
        # -------------------------------------------------

        opa_box = QGroupBox("OPA462 Protection")
        opa_layout = QVBoxLayout(opa_box)

        self.opa_status = QLabel("Waiting for controller status")
        self.opa_status.setAlignment(Qt.AlignCenter)
        self.opa_status.setStyleSheet(
            "font-size: 18px; font-weight: bold; color: gray;"
        )

        self.opa_fault_detail = QLabel(
            "Connect to the controller to read OPA462 status."
        )
        self.opa_fault_detail.setAlignment(Qt.AlignCenter)
        self.opa_fault_detail.setWordWrap(True)

        self.opa_enable_button = QPushButton("Enable / Re-enable OPA462")
        self.opa_enable_button.setMinimumHeight(40)
        self.opa_enable_button.setEnabled(False)
        self.opa_enable_button.clicked.connect(self.request_opa_enable)

        opa_layout.addWidget(self.opa_status)
        opa_layout.addWidget(self.opa_fault_detail)
        opa_layout.addWidget(self.opa_enable_button)

        main_layout.addWidget(opa_box)

        # -------------------------------------------------
        # THERMISTOR MONITORING
        # -------------------------------------------------

        thermistor_box = QGroupBox("Thermistor Monitoring")
        thermistor_layout = QVBoxLayout(thermistor_box)

        status_layout = QHBoxLayout()
        status_layout.addWidget(QLabel("Calibration status:"))

        self.calibration_status = QLabel("Unknown")
        self.calibration_status.setStyleSheet(
            "color: gray; font-weight: bold;"
        )
        status_layout.addWidget(self.calibration_status)
        status_layout.addStretch()

        self.telemetry_status = QLabel("Waiting for telemetry")
        self.telemetry_status.setStyleSheet(
            "color: gray; font-weight: bold;"
        )
        status_layout.addWidget(self.telemetry_status)

        values_layout = QHBoxLayout()

        temperature_column = QVBoxLayout()
        temperature_title = QLabel("Temperature")
        temperature_title.setAlignment(Qt.AlignCenter)
        temperature_title.setStyleSheet("color: gray;")

        self.temperature_display = QLabel("--.-- °C")
        self.temperature_display.setAlignment(Qt.AlignCenter)
        self.temperature_display.setStyleSheet(
            "font-size: 30px; font-weight: bold;"
        )

        temperature_column.addWidget(temperature_title)
        temperature_column.addWidget(self.temperature_display)

        gradient_column = QVBoxLayout()
        gradient_title = QLabel("Temperature gradient")
        gradient_title.setAlignment(Qt.AlignCenter)
        gradient_title.setStyleSheet("color: gray;")

        self.gradient_display = QLabel("--.-- °C/s")
        self.gradient_display.setAlignment(Qt.AlignCenter)
        self.gradient_display.setStyleSheet(
            "font-size: 30px; font-weight: bold;"
        )

        gradient_column.addWidget(gradient_title)
        gradient_column.addWidget(self.gradient_display)

        values_layout.addLayout(temperature_column)
        values_layout.addLayout(gradient_column)

        thermistor_layout.addLayout(status_layout)
        thermistor_layout.addLayout(values_layout)

        main_layout.addWidget(thermistor_box)

        # -------------------------------------------------
        # SERIAL COMMUNICATION LOG
        # -------------------------------------------------

        terminal_box = QGroupBox("Serial Communication")
        terminal_layout = QVBoxLayout(terminal_box)

        self.serial_log = QPlainTextEdit()
        self.serial_log.setReadOnly(True)
        self.serial_log.setMaximumBlockCount(500)
        self.serial_log.setStyleSheet(
            "font-family: Consolas; font-size: 12px;"
        )

        clear_button = QPushButton("Clear Log")
        clear_button.clicked.connect(self.serial_log.clear)

        terminal_layout.addWidget(self.serial_log)
        terminal_layout.addWidget(
            clear_button,
            alignment=Qt.AlignRight
        )

        main_layout.addWidget(terminal_box, stretch=1)

        self.log_message("GUI initialized.")

    # -----------------------------------------------------
    # SETPOINT DISPLAY
    # -----------------------------------------------------

    def update_setpoint_display(self, value=None):
        code = self.setpoint_slider.value()
        voltage = code_to_voltage(code)

        self.voltage_display.setText(
            f"{voltage:.5f} V"
        )

        self.code_display.setText(
            f"DAC code: {code}"
        )

    # -----------------------------------------------------
    # THERMISTOR TELEMETRY DISPLAY
    # -----------------------------------------------------

    def reset_telemetry_display(self):
        self.temperature_display.setText("--.-- °C")
        self.gradient_display.setText("--.-- °C/s")

        self.calibration_status.setText("Unknown")
        self.calibration_status.setStyleSheet(
            "color: gray; font-weight: bold;"
        )

        self.telemetry_status.setText("Waiting for telemetry")
        self.telemetry_status.setStyleSheet(
            "color: gray; font-weight: bold;"
        )

        self.last_telemetry_time = None

        self.opa_present = False
        self.opa_fault_latched = False
        self.opa_fault_active = False
        self.opa_enabled = False
        self.update_opa_display()

    def process_telemetry(self, line):
        """
        Parse:
        TELEMETRY,temp,gradient,calibrated,opa_present,
        fault_latched,fault_active,opa_enabled
        """
        fields = line.split(",")

        if len(fields) != 8 or fields[0].strip() != "TELEMETRY":
            self.log_message(f"WARNING: Invalid telemetry message: {line}")
            return

        try:
            temperature = float(fields[1])
            gradient = float(fields[2])
            calibrated_value = int(fields[3])
            opa_present_value = int(fields[4])
            fault_latched_value = int(fields[5])
            fault_active_value = int(fields[6])
            opa_enabled_value = int(fields[7])
        except ValueError:
            self.log_message(f"WARNING: Invalid telemetry values: {line}")
            return

        if (
            not math.isfinite(temperature)
            or not math.isfinite(gradient)
            or calibrated_value not in (0, 1)
            or opa_present_value not in (0, 1)
            or fault_latched_value not in (0, 1)
            or fault_active_value not in (0, 1)
            or opa_enabled_value not in (0, 1)
        ):
            self.log_message(f"WARNING: Out-of-range telemetry format: {line}")
            return

        self.temperature_display.setText(
            f"{temperature:.2f} °C"
        )
        self.gradient_display.setText(
            f"{gradient:+.3f} °C/s"
        )

        if calibrated_value == 1:
            self.calibration_status.setText("Calibrated")
            self.calibration_status.setStyleSheet(
                "color: green; font-weight: bold;"
            )
        else:
            self.calibration_status.setText("Uncalibrated")
            self.calibration_status.setStyleSheet(
                "color: darkorange; font-weight: bold;"
            )

        self.last_telemetry_time = time.monotonic()
        self.telemetry_status.setText("Telemetry active")
        self.telemetry_status.setStyleSheet(
            "color: green; font-weight: bold;"
        )

        self.opa_present = bool(opa_present_value)
        self.opa_fault_latched = bool(fault_latched_value)
        self.opa_fault_active = bool(fault_active_value)
        self.opa_enabled = bool(opa_enabled_value)

        if self.opa_fault_latched:
            self.setpoint_slider.blockSignals(True)
            self.setpoint_slider.setValue(0)
            self.setpoint_slider.blockSignals(False)
            self.update_setpoint_display()
            self.upload_button.setEnabled(False)
            self.setpoint_slider.setEnabled(False)
        else:
            connected = self.serial_port is not None and self.serial_port.is_open
            self.setpoint_slider.setEnabled(connected)
            self.upload_button.setEnabled(connected)

        self.update_opa_display()

    def update_opa_display(self):
        if not self.opa_present:
            self.opa_status.setText("OPA462 not present")
            self.opa_status.setStyleSheet(
                "font-size: 18px; font-weight: bold; color: gray;"
            )
            self.opa_fault_detail.setText(
                "Prototype B: OPA462 protection is not installed."
            )
            self.opa_enable_button.setText("OPA462 Unavailable")
            self.opa_enable_button.setEnabled(False)
        elif self.opa_fault_active:
            self.opa_status.setText("OPA462 FAULT ACTIVE")
            self.opa_status.setStyleSheet(
                "font-size: 18px; font-weight: bold; color: red;"
            )
            self.opa_fault_detail.setText(
                "The status flag is asserted. The amplifier is disabled "
                "and the DAC setpoint is forced to zero."
            )
            self.opa_enable_button.setText("Waiting for fault to clear")
            self.opa_enable_button.setEnabled(False)
        elif self.opa_fault_latched:
            self.opa_status.setText("FAULT CLEARED — RE-ENABLE REQUIRED")
            self.opa_status.setStyleSheet(
                "font-size: 17px; font-weight: bold; color: darkorange;"
            )
            self.opa_fault_detail.setText(
                "The physical fault flag is inactive, but the fault remains "
                "latched. Press Re-enable to restore amplifier operation. "
                "The DAC will remain at zero."
            )
            self.opa_enable_button.setText("Re-enable OPA462")
            self.opa_enable_button.setEnabled(
                self.serial_port is not None and self.serial_port.is_open
            )
        elif self.opa_enabled:
            self.opa_status.setText("OPA462 ENABLED")
            self.opa_status.setStyleSheet(
                "font-size: 18px; font-weight: bold; color: green;"
            )
            self.opa_fault_detail.setText("No fault is currently reported.")
            self.opa_enable_button.setText("OPA462 Enabled")
            self.opa_enable_button.setEnabled(False)
        else:
            self.opa_status.setText("OPA462 DISABLED")
            self.opa_status.setStyleSheet(
                "font-size: 18px; font-weight: bold; color: gray;"
            )
            self.opa_fault_detail.setText(
                "The amplifier is disabled. Enable it when ready."
            )
            self.opa_enable_button.setText("Enable OPA462")
            self.opa_enable_button.setEnabled(
                self.serial_port is not None and self.serial_port.is_open
            )

    def request_opa_enable(self):
        if not self.serial_port or not self.serial_port.is_open:
            self.log_message("ERROR: Not connected.")
            return

        if self.opa_fault_active:
            self.log_message(
                "Enable request blocked: OPA462 fault is still active."
            )
            return

        try:
            self.serial_port.write(b"ENABLE\n")
            self.log_message("TX -> ESP32: ENABLE")
            self.opa_enable_button.setEnabled(False)
        except (serial.SerialException, OSError) as error:
            self.log_message(f"TRANSMISSION ERROR: {error}")
            self.disconnect_serial()

    def update_telemetry_health(self):
        if self.last_telemetry_time is None:
            return

        age = time.monotonic() - self.last_telemetry_time

        if age > TELEMETRY_TIMEOUT_SECONDS:
            self.telemetry_status.setText("Telemetry stale")
            self.telemetry_status.setStyleSheet(
                "color: red; font-weight: bold;"
            )

    def update_demo_telemetry(self):
        """Generate illustrative telemetry while demo mode is connected."""
        if not self.demo_mode or not self.serial_port:
            return

        now = time.monotonic()

        if now - self.last_demo_telemetry_time < (
            TELEMETRY_DEMO_INTERVAL_MS / 1000.0
        ):
            return

        self.last_demo_telemetry_time = now

        if self.demo_start_time is None:
            self.demo_start_time = now

        elapsed = now - self.demo_start_time

        # Illustrative temperature waveform, not a thermistor model.
        temperature = 25.0 + 1.5 * math.sin(elapsed / 12.0)
        gradient = (1.5 / 12.0) * math.cos(elapsed / 12.0)

        self.process_telemetry(
            f"TELEMETRY,{temperature:.3f},{gradient:.5f},0,1,0,0,"
            f"{int(self.demo_opa_enabled)}"
        )

    # -----------------------------------------------------
    # SERIAL PORT MANAGEMENT
    # -----------------------------------------------------

    def refresh_ports(self):
        current_port = self.port_selector.currentData()

        self.port_selector.clear()

        ports = serial.tools.list_ports.comports()

        for port in ports:
            self.port_selector.addItem(
                f"{port.device} - {port.description}",
                port.device
            )

        if current_port:
            index = self.port_selector.findData(current_port)
            if index >= 0:
                self.port_selector.setCurrentIndex(index)

        if not ports:
            self.port_selector.addItem(
                "No ports detected",
                None
            )

    def demo_mode_changed(self, state):
        if self.serial_port:
            self.disconnect_serial()

        self.demo_mode = (
            state == Qt.CheckState.Checked.value
        )

        self.port_selector.setEnabled(not self.demo_mode)
        self.refresh_button.setEnabled(not self.demo_mode)

        self.demo_start_time = None
        self.reset_telemetry_display()

        if self.demo_mode:
            self.log_message(
                "Demo mode selected. No physical ESP32 required."
            )

    def toggle_connection(self):
        if self.serial_port and self.serial_port.is_open:
            self.disconnect_serial()
        else:
            self.connect_serial()

    def connect_serial(self):
        try:
            if self.demo_mode:
                # PySerial loopback: transmitted data is echoed
                # back to the application.
                self.serial_port = serial.serial_for_url(
                    "loop://",
                    baudrate=BAUD_RATE,
                    timeout=0,
                    write_timeout=1
                )

                self.log_message("Demo serial connection opened.")

            else:
                port = self.port_selector.currentData()

                if not port:
                    self.log_message(
                        "ERROR: No COM port selected."
                    )
                    return

                self.serial_port = serial.Serial(
                    port=port,
                    baudrate=BAUD_RATE,
                    timeout=0,
                    write_timeout=1
                )

                self.log_message(
                    f"Connected to {port}."
                )

            self.rx_buffer.clear()
            self.reset_telemetry_display()

            self.connection_status.setText("Connected")
            self.connection_status.setStyleSheet(
                "color: green; font-weight: bold;"
            )

            self.connect_button.setText("Disconnect")
            self.upload_button.setEnabled(True)
            self.setpoint_slider.setEnabled(True)
            self.update_opa_display()

            self.port_selector.setEnabled(False)
            self.refresh_button.setEnabled(False)

            if self.demo_mode:
                self.demo_start_time = time.monotonic()
                self.last_demo_telemetry_time = 0.0

        except (serial.SerialException, OSError) as error:
            self.log_message(
                f"CONNECTION ERROR: {error}"
            )
            self.disconnect_serial()

    def disconnect_serial(self):
        if self.serial_port:
            try:
                if self.serial_port.is_open:
                    self.serial_port.close()
            except (serial.SerialException, OSError):
                pass

        self.serial_port = None

        self.connection_status.setText("Disconnected")
        self.connection_status.setStyleSheet(
            "color: red; font-weight: bold;"
        )

        self.connect_button.setText("Connect")
        self.upload_button.setEnabled(False)
        self.opa_enable_button.setEnabled(False)
        self.setpoint_slider.setEnabled(False)

        self.port_selector.setEnabled(not self.demo_mode)
        self.refresh_button.setEnabled(not self.demo_mode)

        self.demo_start_time = None
        self.reset_telemetry_display()

        self.log_message("Disconnected.")

    # -----------------------------------------------------
    # DAC COMMAND TRANSMISSION
    # -----------------------------------------------------

    def send_dac_command(self):
        if not self.serial_port or not self.serial_port.is_open:
            self.log_message("ERROR: Not connected.")
            return

        code = self.setpoint_slider.value()
        command = f"{code}\n"

        try:
            self.serial_port.write(command.encode("ascii"))

            self.log_message(
                f"TX -> ESP32: {code}"
            )

        except (serial.SerialException, OSError) as error:
            self.log_message(
                f"TRANSMISSION ERROR: {error}"
            )
            self.disconnect_serial()

    # -----------------------------------------------------
    # SERIAL DATA RECEPTION
    # -----------------------------------------------------

    def read_serial(self):
        if not self.serial_port or not self.serial_port.is_open:
            return

        try:
            available = self.serial_port.in_waiting

            if available:
                self.rx_buffer.extend(
                    self.serial_port.read(available)
                )

            while b"\n" in self.rx_buffer:
                raw_line, _, remaining = (
                    self.rx_buffer.partition(b"\n")
                )

                self.rx_buffer = bytearray(remaining)

                line = raw_line.decode(
                    "utf-8",
                    errors="replace"
                ).strip()

                if not line:
                    continue

                if self.demo_mode:
                    self.process_demo_response(line)
                else:
                    self.process_response(line)

        except (serial.SerialException, OSError) as error:
            self.log_message(
                f"RECEIVE ERROR: {error}"
            )
            self.disconnect_serial()

        # Demo telemetry is generated independently of loopback RX.
        self.update_demo_telemetry()
        self.update_telemetry_health()

    def process_demo_response(self, line):
        # Simulate the ESP32 response to an enable request.
        if line == "ENABLE":
            self.demo_opa_enabled = True
            self.process_response("OPA462_ENABLED")
            return

        # The loopback connection echoes numeric DAC commands.
        if not re.fullmatch(r"\d+", line):
            self.process_response(line)
            return

        code = int(line)

        if not 0 <= code <= DAC_MAX_CODE:
            self.log_message(
                "Demo device received invalid DAC code."
            )
            return

        voltage = code_to_voltage(code)

        self.log_message(
            f"RX <- Demo device: Code {code} received."
        )

        simulated_response = (
            f"Code: {code} | Expected output: "
            f"{voltage:.5f} V"
        )

        self.process_response(simulated_response)

    def process_response(self, line):
        # Telemetry is parsed separately and is not added to the
        # serial log on every update, avoiding a rapidly growing log.
        if line.startswith("TELEMETRY,"):
            self.process_telemetry(line)
            return

        if line == "OPA462_ENABLED":
            self.log_message("ESP32 accepted OPA462 enable request.")
            return

        if line.startswith("ERROR: OPA462 enable rejected"):
            self.log_message(f"ESP32 rejected enable request: {line}")
            self.update_opa_display()
            return

        self.log_message(
            f"RX <- ESP32: {line}"
        )

        match = re.search(
            r"Code:\s*(\d+)\s*\|\s*Expected output:\s*([0-9.]+)\s*V",
            line
        )

        if match:
            code = int(match.group(1))
            voltage = float(match.group(2))

            self.code_display.setText(
                f"Last uploaded DAC code: {code}"
            )

            self.log_message(
                f"ESP32 reports nominal output: {voltage:.5f} V"
            )

    # -----------------------------------------------------
    # GENERAL
    # -----------------------------------------------------

    def log_message(self, message):
        self.serial_log.appendPlainText(message)

    def closeEvent(self, event):
        self.disconnect_serial()
        event.accept()


if __name__ == "__main__":
    app = QApplication(sys.argv)

    window = ControllerGUI()
    window.showMaximized()

    sys.exit(app.exec())
