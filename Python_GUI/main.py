import sys
import re
import time
import serial
import serial.tools.list_ports

from PySide6.QtCore import Qt, QTimer, QPointF, QMargins
from PySide6.QtGui import QColor, QPalette, QPainter, QPen
from PySide6.QtWidgets import (
    QApplication,
    QButtonGroup,
    QCheckBox,
    QComboBox,
    QDoubleSpinBox,
    QFrame,
    QGridLayout,
    QGroupBox,
    QHBoxLayout,
    QLabel,
    QLineEdit,
    QMainWindow,
    QPushButton,
    QPlainTextEdit,
    QScrollArea,
    QSizePolicy,
    QSlider,
    QSpinBox,
    QSplitter,
    QVBoxLayout,
    QWidget,
)
from PySide6.QtCharts import QChart, QChartView, QLineSeries, QValueAxis

from demo_device import DemoDevice

BAUD_RATE = 115200
DAC_MAX_CODE = 65535
DAC_REFERENCE_VOLTAGE = 2.5

# GUI telemetry supervision.
TELEMETRY_TIMEOUT_SECONDS = 1.5
TELEMETRY_FIELDS = 19
PLOT_WINDOW_SECONDS = 120.0

# Dark theme colours.
BG = "#16181d"
PANEL = "#1e2128"
CARD = "#252932"
BORDER = "#333845"
TEXT = "#e6e8ee"
MUTED = "#9aa1b1"
ACCENT = "#5b9cf5"
GREEN = "#4cc38a"
ORANGE = "#f0a54a"
RED = "#f06a6a"
GRAY = "#7d8494"
TEMP_COLOR = "#f0a54a"
BIAS_COLOR = "#5b9cf5"


def code_to_voltage(code):
    """Calculate the nominal DAC output for a 16-bit DAC code."""
    return DAC_REFERENCE_VOLTAGE * code / 65536.0


def apply_dark_theme(app):
    app.setStyle("Fusion")

    palette = QPalette()
    palette.setColor(QPalette.Window, QColor(BG))
    palette.setColor(QPalette.WindowText, QColor(TEXT))
    palette.setColor(QPalette.Base, QColor(PANEL))
    palette.setColor(QPalette.AlternateBase, QColor(CARD))
    palette.setColor(QPalette.ToolTipBase, QColor(CARD))
    palette.setColor(QPalette.ToolTipText, QColor(TEXT))
    palette.setColor(QPalette.Text, QColor(TEXT))
    palette.setColor(QPalette.Button, QColor(CARD))
    palette.setColor(QPalette.ButtonText, QColor(TEXT))
    palette.setColor(QPalette.Highlight, QColor(ACCENT))
    palette.setColor(QPalette.HighlightedText, QColor("#ffffff"))
    palette.setColor(QPalette.PlaceholderText, QColor(MUTED))
    for role in (QPalette.WindowText, QPalette.Text, QPalette.ButtonText):
        palette.setColor(QPalette.Disabled, role, QColor("#5d6372"))
    app.setPalette(palette)

    app.setStyleSheet(f"""
        QWidget {{ font-size: 13px; }}
        QGroupBox {{
            background: {PANEL}; border: 1px solid {BORDER};
            border-radius: 8px; margin-top: 14px; padding: 10px 10px 10px 10px;
            font-weight: 600;
        }}
        QGroupBox::title {{
            subcontrol-origin: margin; left: 12px; padding: 0 4px;
            color: {MUTED};
        }}
        QPushButton {{
            background: {CARD}; border: 1px solid {BORDER};
            border-radius: 6px; padding: 6px 12px;
        }}
        QPushButton:hover {{ border-color: {ACCENT}; }}
        QPushButton:disabled {{ color: #5d6372; border-color: #2a2e38; }}
        QPushButton#primary {{
            background: {ACCENT}; border: none; color: white; font-weight: 600;
        }}
        QPushButton#primary:disabled {{ background: #2c3a52; color: #6f7a90; }}
        QPushButton#segment {{
            border-radius: 0; padding: 8px 0; font-weight: 600;
        }}
        QPushButton#segment:checked {{
            background: {ACCENT}; color: white; border-color: {ACCENT};
        }}
        QComboBox, QSpinBox, QDoubleSpinBox, QLineEdit {{
            background: {CARD}; border: 1px solid {BORDER};
            border-radius: 6px; padding: 4px 6px; min-height: 22px;
        }}
        QPlainTextEdit {{
            background: #111318; border: 1px solid {BORDER}; border-radius: 6px;
            font-family: Consolas, "DejaVu Sans Mono", monospace; font-size: 12px;
        }}
        QSlider::groove:horizontal {{
            height: 6px; background: {CARD}; border-radius: 3px;
        }}
        QSlider::sub-page:horizontal {{ background: {ACCENT}; border-radius: 3px; }}
        QSlider::handle:horizontal {{
            background: white; width: 16px; margin: -6px 0; border-radius: 8px;
        }}
        QFrame#card {{
            background: {CARD}; border: 1px solid {BORDER}; border-radius: 8px;
        }}
        QScrollArea {{ border: none; background: transparent; }}
        QSplitter::handle {{ background: {BG}; }}
    """)


class ValueCard(QFrame):
    """Small dashboard tile: title, large value, optional sub-line."""

    def __init__(self, title):
        super().__init__()
        self.setObjectName("card")
        self.setMinimumWidth(150)
        self.setMinimumHeight(80)
        self.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Fixed)

        layout = QVBoxLayout(self)
        layout.setContentsMargins(12, 8, 12, 8)
        layout.setSpacing(2)

        self.title = QLabel(title)
        self.title.setStyleSheet(f"color: {MUTED}; font-size: 12px;")

        self.value = QLabel("--")
        self.value.setStyleSheet("font-size: 22px; font-weight: 600;")

        self.sub = QLabel("")
        self.sub.setStyleSheet(f"color: {MUTED}; font-size: 11px;")

        layout.addWidget(self.title)
        layout.addWidget(self.value)
        layout.addWidget(self.sub)

    def set(self, value, sub=None, color=None):
        self.value.setText(value)
        self.value.setStyleSheet(
            f"font-size: 22px; font-weight: 600; color: {color or TEXT};"
        )
        if sub is not None:
            self.sub.setText(sub)


def badge(text, color):
    c = QColor(color)
    rgb = f"{c.red()}, {c.green()}, {c.blue()}"
    return (
        f"background: rgba({rgb}, 40); color: {color};"
        f"border: 1px solid rgba({rgb}, 110);"
        "border-radius: 10px; padding: 2px 10px; font-weight: 600;"
    )


class ControllerGUI(QMainWindow):
    def __init__(self):
        super().__init__()

        self.setWindowTitle("APD Bias Controller")
        self.setMinimumSize(1100, 780)

        self.serial_port = None
        self.rx_buffer = bytearray()
        self.demo_mode = False

        self.last_telemetry_time = None
        self.plot_t0 = None

        self.opa_present = False
        self.opa_fault_latched = False
        self.opa_fault_active = False
        self.opa_enabled = False

        self.device_mode = None
        self.device_config = None
        self.last_temperature = None

        self.build_interface()
        self.refresh_ports()
        self.update_setpoint_display()
        self.reset_telemetry_display()
        self.set_connected_controls(False)

        self.serial_timer = QTimer(self)
        self.serial_timer.timeout.connect(self.read_serial)
        self.serial_timer.start(30)

    # =====================================================
    # INTERFACE
    # =====================================================

    def build_interface(self):
        central = QWidget()
        self.setCentralWidget(central)

        root = QVBoxLayout(central)
        root.setContentsMargins(14, 10, 14, 14)
        root.setSpacing(10)

        root.addLayout(self.build_header())

        splitter = QSplitter(Qt.Horizontal)
        splitter.setChildrenCollapsible(False)

        left = QWidget()
        left_layout = QVBoxLayout(left)
        left_layout.setContentsMargins(0, 0, 6, 0)
        left_layout.setSpacing(10)
        left_layout.addWidget(self.build_mode_box())
        left_layout.addWidget(self.build_setpoint_box())
        left_layout.addWidget(self.build_calibration_box())
        left_layout.addWidget(self.build_opa_box())
        left_layout.addStretch()

        left_scroll = QScrollArea()
        left_scroll.setWidgetResizable(True)
        left_scroll.setHorizontalScrollBarPolicy(Qt.ScrollBarAlwaysOff)
        left_scroll.setWidget(left)
        left_scroll.setMinimumWidth(420)

        right = QWidget()
        right_layout = QVBoxLayout(right)
        right_layout.setContentsMargins(6, 0, 0, 0)
        right_layout.setSpacing(10)
        right_layout.addWidget(self.build_status_box())

        right_split = QSplitter(Qt.Vertical)
        right_split.setChildrenCollapsible(False)
        right_split.addWidget(self.build_chart_box())
        right_split.addWidget(self.build_log_box())
        right_split.setStretchFactor(0, 3)
        right_split.setStretchFactor(1, 2)
        right_split.setSizes([460, 170])
        right_layout.addWidget(right_split, stretch=1)

        splitter.addWidget(left_scroll)
        splitter.addWidget(right)
        splitter.setStretchFactor(0, 0)
        splitter.setStretchFactor(1, 1)
        splitter.setSizes([460, 900])

        root.addWidget(splitter, stretch=1)

        self.log_message("GUI initialized.")

    def build_header(self):
        layout = QHBoxLayout()
        layout.setSpacing(8)

        title_col = QVBoxLayout()
        title_col.setSpacing(0)
        title = QLabel("APD Bias Controller")
        title.setStyleSheet("font-size: 22px; font-weight: 700;")
        subtitle = QLabel("ESP32 · USB serial · thermal compensation")
        subtitle.setStyleSheet(f"color: {MUTED};")
        title_col.addWidget(title)
        title_col.addWidget(subtitle)
        layout.addLayout(title_col)
        layout.addStretch()

        self.port_selector = QComboBox()
        self.port_selector.setMinimumWidth(240)
        self.port_selector.setSizeAdjustPolicy(
            QComboBox.AdjustToMinimumContentsLengthWithIcon
        )

        self.refresh_button = QPushButton("Refresh")
        self.refresh_button.clicked.connect(self.refresh_ports)

        self.demo_checkbox = QCheckBox("Demo (no ESP32)")
        self.demo_checkbox.stateChanged.connect(self.demo_mode_changed)

        self.connect_button = QPushButton("Connect")
        self.connect_button.setObjectName("primary")
        self.connect_button.setMinimumWidth(110)
        self.connect_button.clicked.connect(self.toggle_connection)

        self.connection_status = QLabel("Disconnected")
        self.connection_status.setStyleSheet(badge("", RED))

        layout.addWidget(QLabel("Port"))
        layout.addWidget(self.port_selector)
        layout.addWidget(self.refresh_button)
        layout.addWidget(self.demo_checkbox)
        layout.addWidget(self.connect_button)
        layout.addWidget(self.connection_status)
        return layout

    def build_mode_box(self):
        box = QGroupBox("Control mode")
        layout = QVBoxLayout(box)

        seg = QHBoxLayout()
        seg.setSpacing(0)
        self.passive_button = QPushButton("Passive")
        self.active_button = QPushButton("Active")
        self.mode_group = QButtonGroup(self)
        self.mode_group.setExclusive(True)
        for b in (self.passive_button, self.active_button):
            b.setObjectName("segment")
            b.setCheckable(True)
            self.mode_group.addButton(b)
            seg.addWidget(b)
        self.passive_button.setChecked(True)
        self.passive_button.clicked.connect(lambda: self.request_mode("PASSIVE"))
        self.active_button.clicked.connect(lambda: self.request_mode("ACTIVE"))

        self.mode_description = QLabel()
        self.mode_description.setWordWrap(True)
        self.mode_description.setStyleSheet(f"color: {MUTED};")

        layout.addLayout(seg)
        layout.addWidget(self.mode_description)
        self.update_mode_description("PASSIVE")
        return box

    def build_setpoint_box(self):
        self.setpoint_box = QGroupBox("DAC setpoint")
        layout = QVBoxLayout(self.setpoint_box)
        layout.setSpacing(6)

        self.setpoint_caption = QLabel("Selected DAC output")
        self.setpoint_caption.setStyleSheet(f"color: {MUTED};")

        self.voltage_display = QLabel("0.00000 V")
        self.voltage_display.setAlignment(Qt.AlignCenter)
        self.voltage_display.setStyleSheet("font-size: 30px; font-weight: 700;")
        self.voltage_display.setMinimumHeight(44)

        self.code_display = QLabel("")
        self.code_display.setAlignment(Qt.AlignCenter)
        self.code_display.setWordWrap(True)
        self.code_display.setStyleSheet(f"color: {MUTED};")

        self.setpoint_slider = QSlider(Qt.Horizontal)
        self.setpoint_slider.setRange(0, DAC_MAX_CODE)
        self.setpoint_slider.setSingleStep(1)
        self.setpoint_slider.setPageStep(5)

        self.setpoint_spin = QSpinBox()
        self.setpoint_spin.setRange(0, DAC_MAX_CODE)
        self.setpoint_spin.setMinimumWidth(90)

        self.setpoint_slider.valueChanged.connect(self.setpoint_spin.setValue)
        self.setpoint_spin.valueChanged.connect(self.setpoint_slider.setValue)
        self.setpoint_slider.valueChanged.connect(self.update_setpoint_display)

        slider_row = QHBoxLayout()
        slider_row.addWidget(self.setpoint_slider, stretch=1)
        slider_row.addWidget(self.setpoint_spin)

        slider_labels = QHBoxLayout()
        lo = QLabel("0 V")
        hi = QLabel("2.5 V DAC")
        for w in (lo, hi):
            w.setStyleSheet(f"color: {MUTED}; font-size: 11px;")
        slider_labels.addWidget(lo)
        slider_labels.addStretch()
        slider_labels.addWidget(hi)

        buttons = QHBoxLayout()
        self.upload_button = QPushButton("Upload setpoint")
        self.upload_button.setObjectName("primary")
        self.upload_button.setMinimumHeight(36)
        self.upload_button.clicked.connect(self.send_dac_command)

        self.zero_button = QPushButton("Output off (0)")
        self.zero_button.setMinimumHeight(36)
        self.zero_button.clicked.connect(self.send_zero)

        buttons.addWidget(self.upload_button, stretch=2)
        buttons.addWidget(self.zero_button, stretch=1)

        layout.addWidget(self.setpoint_caption)
        layout.addWidget(self.voltage_display)
        layout.addWidget(self.code_display)
        layout.addLayout(slider_row)
        layout.addLayout(slider_labels)
        layout.addLayout(buttons)
        return self.setpoint_box

    def build_calibration_box(self):
        box = QGroupBox("Calibration (stored on ESP32)")
        grid = QGridLayout(box)
        grid.setHorizontalSpacing(8)
        grid.setVerticalSpacing(6)
        grid.setColumnStretch(1, 1)

        def dspin(lo, hi, dec, step, suffix):
            s = QDoubleSpinBox()
            s.setRange(lo, hi)
            s.setDecimals(dec)
            s.setSingleStep(step)
            s.setSuffix(suffix)
            s.setKeyboardTracking(False)
            return s

        self.cal_vs = dspin(2.5, 3.6, 4, 0.001, " V")
        self.cal_tref = dspin(-30, 100, 2, 0.1, " °C")
        self.cal_k = dspin(0, 5, 4, 0.01, " V/°C")
        self.cal_slope = dspin(1e-6, 0.1, 7, 1e-5, " V/code")
        self.cal_offset = dspin(-200, 200, 3, 0.1, " V")
        self.cal_maxcode = QSpinBox()
        self.cal_maxcode.setRange(0, DAC_MAX_CODE)

        self.tref_now_button = QPushButton("Use current T")
        self.tref_now_button.clicked.connect(lambda: self.send_command("TREF NOW"))

        rows = [
            ("Divider supply V_s", self.cal_vs, None),
            ("Reference temp T_ref", self.cal_tref, self.tref_now_button),
            ("APD tempco k", self.cal_k, None),
            ("HV slope", self.cal_slope, None),
            ("HV offset", self.cal_offset, None),
            ("Max DAC code", self.cal_maxcode, None),
        ]
        for r, (name, widget, extra) in enumerate(rows):
            label = QLabel(name)
            label.setStyleSheet(f"color: {MUTED};")
            grid.addWidget(label, r, 0)
            grid.addWidget(widget, r, 1)
            if extra:
                grid.addWidget(extra, r, 2)

        self.cal_flags = QLabel("Not read from device")
        self.cal_flags.setWordWrap(True)
        self.cal_flags.setStyleSheet(f"color: {MUTED}; font-size: 12px;")
        grid.addWidget(self.cal_flags, len(rows), 0, 1, 3)

        btns = QHBoxLayout()
        self.cal_read_button = QPushButton("Read from device")
        self.cal_read_button.clicked.connect(lambda: self.send_command("GET CONFIG"))
        self.cal_apply_button = QPushButton("Apply changes")
        self.cal_apply_button.setObjectName("primary")
        self.cal_apply_button.clicked.connect(self.apply_calibration)
        btns.addWidget(self.cal_read_button)
        btns.addWidget(self.cal_apply_button)
        grid.addLayout(btns, len(rows) + 1, 0, 1, 3)
        return box

    def build_opa_box(self):
        box = QGroupBox("OPA462 protection")
        layout = QVBoxLayout(box)

        self.opa_status = QLabel("Waiting for controller status")
        self.opa_status.setAlignment(Qt.AlignCenter)
        self.opa_status.setWordWrap(True)

        self.opa_fault_detail = QLabel("Connect to the controller to read OPA462 status.")
        self.opa_fault_detail.setAlignment(Qt.AlignCenter)
        self.opa_fault_detail.setWordWrap(True)
        self.opa_fault_detail.setStyleSheet(f"color: {MUTED};")

        self.opa_enable_button = QPushButton("Enable / Re-enable OPA462")
        self.opa_enable_button.setMinimumHeight(34)
        self.opa_enable_button.clicked.connect(self.request_opa_enable)

        layout.addWidget(self.opa_status)
        layout.addWidget(self.opa_fault_detail)
        layout.addWidget(self.opa_enable_button)
        return box

    def build_status_box(self):
        box = QGroupBox("Live status")
        layout = QVBoxLayout(box)

        badges = QHBoxLayout()
        self.mode_badge = QLabel("Mode: --")
        self.sensor_badge = QLabel("Thermistor: --")
        self.calibration_status = QLabel("V_s: --")
        self.telemetry_status = QLabel("Waiting for telemetry")
        for w in (self.mode_badge, self.sensor_badge,
                  self.calibration_status, self.telemetry_status):
            badges.addWidget(w)
        badges.addStretch()

        grid = QGridLayout()
        grid.setSpacing(8)
        self.card_temp = ValueCard("Temperature")
        self.card_grad = ValueCard("Gradient")
        self.card_dt = ValueCard("ΔT from T_ref")
        self.card_corr = ValueCard("Bias correction")
        self.card_code = ValueCard("Applied DAC code")
        self.card_bias = ValueCard("Est. APD bias")
        cards = [self.card_temp, self.card_grad, self.card_dt,
                 self.card_corr, self.card_code, self.card_bias]
        for i, c in enumerate(cards):
            grid.addWidget(c, i // 3, i % 3)
        for col in range(3):
            grid.setColumnStretch(col, 1)

        layout.addLayout(badges)
        layout.addLayout(grid)
        return box

    def build_chart_box(self):
        box = QGroupBox("Temperature and bias")
        layout = QVBoxLayout(box)
        layout.setContentsMargins(4, 8, 4, 4)

        self.temp_series = QLineSeries()
        self.temp_series.setName("Temperature (°C)")
        self.temp_series.setPen(QPen(QColor(TEMP_COLOR), 2))

        self.bias_series = QLineSeries()
        self.bias_series.setName("Est. bias (V)")
        self.bias_series.setPen(QPen(QColor(BIAS_COLOR), 2))

        chart = QChart()
        chart.setTheme(QChart.ChartThemeDark)
        chart.setBackgroundBrush(QColor(PANEL))
        chart.setBackgroundRoundness(0)
        chart.setMargins(QMargins(4, 4, 4, 4))
        chart.legend().setAlignment(Qt.AlignTop)
        chart.legend().setLabelColor(QColor(TEXT))
        chart.addSeries(self.temp_series)
        chart.addSeries(self.bias_series)
        # Theme resets pens; re-apply.
        self.temp_series.setPen(QPen(QColor(TEMP_COLOR), 2))
        self.bias_series.setPen(QPen(QColor(BIAS_COLOR), 2))

        self.axis_x = QValueAxis()
        self.axis_x.setTitleText("Time (s)")
        self.axis_x.setLabelFormat("%.0f")
        self.axis_x.setRange(0, PLOT_WINDOW_SECONDS)

        self.axis_temp = QValueAxis()
        self.axis_temp.setTitleText("°C")
        self.axis_temp.setLabelFormat("%.2f")
        self.axis_temp.setLabelsColor(QColor(TEMP_COLOR))
        self.axis_temp.setRange(20, 30)

        self.axis_bias = QValueAxis()
        self.axis_bias.setTitleText("V")
        self.axis_bias.setLabelFormat("%.2f")
        self.axis_bias.setLabelsColor(QColor(BIAS_COLOR))
        self.axis_bias.setRange(0, 1)

        for ax in (self.axis_x, self.axis_temp, self.axis_bias):
            ax.setGridLineColor(QColor(BORDER))
            ax.setLinePenColor(QColor(BORDER))
            ax.setTitleBrush(QColor(MUTED))
        self.axis_x.setLabelsColor(QColor(MUTED))

        chart.addAxis(self.axis_x, Qt.AlignBottom)
        chart.addAxis(self.axis_temp, Qt.AlignLeft)
        chart.addAxis(self.axis_bias, Qt.AlignRight)
        self.temp_series.attachAxis(self.axis_x)
        self.temp_series.attachAxis(self.axis_temp)
        self.bias_series.attachAxis(self.axis_x)
        self.bias_series.attachAxis(self.axis_bias)
        self.axis_bias.setGridLineVisible(False)

        self.chart = chart
        view = QChartView(chart)
        view.setRenderHint(QPainter.Antialiasing)
        view.setMinimumHeight(200)
        view.setStyleSheet(f"background: {PANEL};")

        clear = QPushButton("Clear plot")
        clear.clicked.connect(self.clear_plot)

        top = QHBoxLayout()
        hint = QLabel("Passive: bias flat while T drifts · Active: bias follows T")
        hint.setStyleSheet(f"color: {MUTED}; font-size: 12px;")
        top.addWidget(hint)
        top.addStretch()
        top.addWidget(clear)

        layout.addLayout(top)
        layout.addWidget(view, stretch=1)
        return box

    def build_log_box(self):
        box = QGroupBox("Serial communication")
        layout = QVBoxLayout(box)

        self.serial_log = QPlainTextEdit()
        self.serial_log.setReadOnly(True)
        self.serial_log.setMaximumBlockCount(500)
        self.serial_log.setMinimumHeight(70)

        row = QHBoxLayout()
        self.command_input = QLineEdit()
        self.command_input.setPlaceholderText(
            "Raw command, e.g. SET VS 3.291  ·  SET SLOPE 0.0024  ·  GET CONFIG"
        )
        self.command_input.returnPressed.connect(self.send_raw_command)
        self.send_raw_button = QPushButton("Send")
        self.send_raw_button.clicked.connect(self.send_raw_command)
        clear_button = QPushButton("Clear log")
        clear_button.clicked.connect(self.serial_log.clear)
        row.addWidget(self.command_input, stretch=1)
        row.addWidget(self.send_raw_button)
        row.addWidget(clear_button)

        layout.addWidget(self.serial_log)
        layout.addLayout(row)
        return box

    # =====================================================
    # DISPLAY HELPERS
    # =====================================================

    def update_mode_description(self, mode):
        if mode == "ACTIVE":
            self.mode_description.setText(
                "Active: the setpoint is the bias that gives the desired APD gain "
                "at T_ref. The ESP32 adds k·(T − T_ref) so V_bias tracks the "
                "breakdown voltage and the gain stays constant."
            )
        else:
            self.mode_description.setText(
                "Passive: the setpoint code is written to the DAC directly. "
                "The thermistor is monitored but does not change the output."
            )

    def bias_estimate(self, code):
        if not self.device_config:
            return None
        return self.device_config["slope"] * code + self.device_config["offset"]

    def update_setpoint_display(self, value=None):
        code = self.setpoint_slider.value()
        mode = self.device_mode or (
            "ACTIVE" if self.active_button.isChecked() else "PASSIVE"
        )
        bias = self.bias_estimate(code)
        bias_txt = f"≈ {bias:.2f} V bias" if bias is not None else "bias: read calibration"

        if mode == "ACTIVE":
            self.setpoint_box.setTitle("Gain setpoint (bias at T_ref)")
            self.setpoint_caption.setText("Desired APD bias at the reference temperature")
            if bias is not None:
                self.voltage_display.setText(f"{bias:.2f} V")
            else:
                self.voltage_display.setText(f"code {code}")
            tref = self.device_config["t_ref"] if self.device_config else None
            tref_txt = f"T_ref = {tref:.2f} °C" if tref is not None else "T_ref: --"
            self.code_display.setText(
                f"Code {code}  ·  DAC {code_to_voltage(code):.4f} V  ·  {tref_txt}"
            )
        else:
            self.setpoint_box.setTitle("DAC setpoint")
            self.setpoint_caption.setText("Selected DAC output")
            self.voltage_display.setText(f"{code_to_voltage(code):.5f} V")
            self.code_display.setText(f"Code {code}  ·  {bias_txt}")

    def set_connected_controls(self, connected):
        locked = self.opa_fault_latched
        for w in (self.passive_button, self.active_button,
                  self.cal_read_button, self.cal_apply_button,
                  self.tref_now_button, self.send_raw_button,
                  self.command_input, self.zero_button):
            w.setEnabled(connected)
        self.setpoint_slider.setEnabled(connected and not locked)
        self.setpoint_spin.setEnabled(connected and not locked)
        self.upload_button.setEnabled(connected and not locked)

    def reset_telemetry_display(self):
        for c in (self.card_temp, self.card_grad, self.card_dt,
                  self.card_corr, self.card_code, self.card_bias):
            c.set("--", "")

        self.mode_badge.setText("Mode: --")
        self.mode_badge.setStyleSheet(badge("", GRAY))
        self.sensor_badge.setText("Thermistor: --")
        self.sensor_badge.setStyleSheet(badge("", GRAY))
        self.calibration_status.setText("V_s: --")
        self.calibration_status.setStyleSheet(badge("", GRAY))
        self.telemetry_status.setText("Waiting for telemetry")
        self.telemetry_status.setStyleSheet(badge("", GRAY))

        self.last_telemetry_time = None
        self.device_mode = None

        self.opa_present = False
        self.opa_fault_latched = False
        self.opa_fault_active = False
        self.opa_enabled = False
        self.update_opa_display()

    def clear_plot(self):
        self.temp_series.clear()
        self.bias_series.clear()
        self.plot_t0 = None

    def add_plot_point(self, temperature, bias):
        now = time.monotonic()
        if self.plot_t0 is None:
            self.plot_t0 = now
        t = now - self.plot_t0

        self.temp_series.append(QPointF(t, temperature))
        # Output-off points would stretch the bias axis down to 0 V.
        if bias is not None:
            self.bias_series.append(QPointF(t, bias))

        t_min = t - PLOT_WINDOW_SECONDS
        for s in (self.temp_series, self.bias_series):
            n = 0
            while n < s.count() and s.at(n).x() < t_min:
                n += 1
            if n:
                s.removePoints(0, n)

        self.axis_x.setRange(max(0.0, t_min), max(PLOT_WINDOW_SECONDS, t))
        self.fit_axis(self.axis_temp, self.temp_series, 0.5)
        self.fit_axis(self.axis_bias, self.bias_series, 0.5)

    @staticmethod
    def fit_axis(axis, series, min_span):
        if series.count() == 0:
            return
        ys = [series.at(i).y() for i in range(series.count())]
        lo, hi = min(ys), max(ys)
        mid = (lo + hi) / 2
        span = max(hi - lo, min_span) * 1.2
        axis.setRange(mid - span / 2, mid + span / 2)

    # =====================================================
    # TELEMETRY
    # =====================================================

    def process_telemetry(self, line):
        """
        TELEMETRY,temp,gradient,calibrated,opa_present,fault_latched,
        fault_active,opa_enabled,mode,setpoint,applied,correction_v,
        t_ref,therm_mv,therm_ohm,sensor_ok,holding,limited,bias_est_v
        """
        f = [x.strip() for x in line.split(",")]
        if len(f) != TELEMETRY_FIELDS or f[0] != "TELEMETRY":
            self.log_message(f"WARNING: Invalid telemetry message: {line}")
            return

        try:
            temperature = float(f[1])
            gradient = float(f[2])
            flags = [int(f[i]) for i in (3, 4, 5, 6, 7)]
            mode = f[8]
            setpoint = int(f[9])
            applied = int(f[10])
            correction = float(f[11])
            t_ref = float(f[12])
            therm_mv = float(f[13])
            therm_ohm = float(f[14])
            sensor_ok, holding, limited = (int(f[15]), int(f[16]), int(f[17]))
            bias = float(f[18])
        except ValueError:
            self.log_message(f"WARNING: Invalid telemetry values: {line}")
            return

        calibrated, opa_present, fault_latched, fault_active, opa_enabled = flags
        if mode not in ("ACTIVE", "PASSIVE") or any(
            v not in (0, 1) for v in flags + [sensor_ok, holding, limited]
        ):
            self.log_message(f"WARNING: Out-of-range telemetry format: {line}")
            return

        self.last_telemetry_time = time.monotonic()
        self.telemetry_status.setText("Telemetry active")
        self.telemetry_status.setStyleSheet(badge("", GREEN))

        # Mode.
        if mode != self.device_mode:
            self.device_mode = mode
            btn = self.active_button if mode == "ACTIVE" else self.passive_button
            btn.setChecked(True)
            self.update_mode_description(mode)
            self.update_setpoint_display()
        self.mode_badge.setText(f"Mode: {mode.title()}")
        self.mode_badge.setStyleSheet(badge("", ACCENT if mode == "ACTIVE" else GRAY))

        # Sensor.
        sensor_valid = sensor_ok == 1 and temperature > -900
        if not sensor_valid:
            self.sensor_badge.setText("Thermistor: FAULT")
            self.sensor_badge.setStyleSheet(badge("", RED))
        elif holding:
            self.sensor_badge.setText("Thermistor: holding")
            self.sensor_badge.setStyleSheet(badge("", ORANGE))
        else:
            self.sensor_badge.setText("Thermistor: OK")
            self.sensor_badge.setStyleSheet(badge("", GREEN))

        if calibrated:
            self.calibration_status.setText("V_s measured")
            self.calibration_status.setStyleSheet(badge("", GREEN))
        else:
            self.calibration_status.setText("V_s nominal")
            self.calibration_status.setStyleSheet(badge("", ORANGE))

        # Cards.
        ohm_txt = f"{therm_ohm:,.0f} Ω" if therm_ohm > 0 else "-- Ω"
        if sensor_valid:
            self.last_temperature = temperature
            self.card_temp.set(f"{temperature:.2f} °C", f"{therm_mv:.0f} mV · {ohm_txt}")
            self.card_grad.set(f"{gradient * 60:+.3f} °C/min", f"{gradient:+.4f} °C/s")
            dt = temperature - t_ref
            self.card_dt.set(f"{dt:+.2f} °C", f"T_ref = {t_ref:.2f} °C")
        else:
            self.card_temp.set("FAULT", f"{therm_mv:.0f} mV", RED)
            self.card_grad.set("--", "")
            self.card_dt.set("--", f"T_ref = {t_ref:.2f} °C")

        if mode == "ACTIVE":
            k = self.device_config["slope"] if self.device_config else None
            codes = f"{round(correction / k):+d} codes" if k else ""
            self.card_corr.set(
                f"{correction:+.2f} V",
                ("LIMITED · " if limited else "") + codes,
                ORANGE if limited else TEXT,
            )
        else:
            self.card_corr.set("off", "passive mode", MUTED)

        self.card_code.set(
            f"{applied}",
            f"setpoint {setpoint}",
            ORANGE if (limited and mode == "PASSIVE") else TEXT,
        )
        nominal = not (self.device_config and self.device_config["bias_cal"])
        self.card_bias.set(
            f"{bias:.2f} V",
            "nominal slope — calibrate" if nominal else "from calibration",
            ORANGE if nominal else TEXT,
        )

        if sensor_valid:
            self.add_plot_point(temperature, bias if applied > 0 else None)

        # OPA462.
        self.opa_present = bool(opa_present)
        self.opa_fault_latched = bool(fault_latched)
        self.opa_fault_active = bool(fault_active)
        self.opa_enabled = bool(opa_enabled)

        if self.opa_fault_latched:
            self.setpoint_slider.blockSignals(True)
            self.setpoint_slider.setValue(0)
            self.setpoint_slider.blockSignals(False)
            self.setpoint_spin.blockSignals(True)
            self.setpoint_spin.setValue(0)
            self.setpoint_spin.blockSignals(False)
            self.update_setpoint_display()

        self.set_connected_controls(self.is_connected())
        self.update_opa_display()

    def process_config(self, line):
        f = line.split(",")
        if len(f) != 9:
            self.log_message(f"WARNING: Invalid config message: {line}")
            return
        try:
            cfg = {
                "vs": float(f[1]), "t_ref": float(f[2]), "k": float(f[3]),
                "slope": float(f[4]), "offset": float(f[5]),
                "maxcode": int(f[6]), "bias_cal": int(f[7]) == 1,
                "vs_measured": int(f[8]) == 1,
            }
        except ValueError:
            self.log_message(f"WARNING: Invalid config values: {line}")
            return

        self.device_config = cfg
        self.cal_vs.setValue(cfg["vs"])
        self.cal_tref.setValue(cfg["t_ref"])
        self.cal_k.setValue(cfg["k"])
        self.cal_slope.setValue(cfg["slope"])
        self.cal_offset.setValue(cfg["offset"])
        self.cal_maxcode.setValue(cfg["maxcode"])

        notes = []
        notes.append("V_s measured" if cfg["vs_measured"] else "V_s is the 3.3 V nominal")
        notes.append(
            "HV slope calibrated" if cfg["bias_cal"]
            else "HV slope is the nominal placeholder"
        )
        color = GREEN if (cfg["vs_measured"] and cfg["bias_cal"]) else ORANGE
        self.cal_flags.setText(" · ".join(notes))
        self.cal_flags.setStyleSheet(f"color: {color}; font-size: 12px;")

        self.setpoint_slider.setMaximum(cfg["maxcode"])
        self.setpoint_spin.setMaximum(cfg["maxcode"])
        self.axis_bias.setTitleText("V" if cfg["bias_cal"] else "V (nominal)")
        self.update_setpoint_display()

    def update_opa_display(self):
        connected = self.is_connected()

        def status(text, color, size=16):
            self.opa_status.setText(text)
            self.opa_status.setStyleSheet(
                f"font-size: {size}px; font-weight: 700; color: {color};"
            )

        if not self.opa_present:
            status("OPA462 not present", GRAY)
            self.opa_fault_detail.setText(
                "Prototype B: OPA462 protection is not installed."
            )
            self.opa_enable_button.setText("OPA462 unavailable")
            self.opa_enable_button.setEnabled(False)
        elif self.opa_fault_active:
            status("OPA462 FAULT ACTIVE", RED)
            self.opa_fault_detail.setText(
                "The status flag is asserted. The amplifier is disabled "
                "and the DAC setpoint is forced to zero."
            )
            self.opa_enable_button.setText("Waiting for fault to clear")
            self.opa_enable_button.setEnabled(False)
        elif self.opa_fault_latched:
            status("FAULT CLEARED — RE-ENABLE REQUIRED", ORANGE, 14)
            self.opa_fault_detail.setText(
                "The physical fault flag is inactive, but the fault remains "
                "latched. Press Re-enable to restore amplifier operation. "
                "The DAC will remain at zero."
            )
            self.opa_enable_button.setText("Re-enable OPA462")
            self.opa_enable_button.setEnabled(connected)
        elif self.opa_enabled:
            status("OPA462 ENABLED", GREEN)
            self.opa_fault_detail.setText("No fault is currently reported.")
            self.opa_enable_button.setText("OPA462 enabled")
            self.opa_enable_button.setEnabled(False)
        else:
            status("OPA462 DISABLED", GRAY)
            self.opa_fault_detail.setText(
                "The amplifier is disabled. Enable it when ready."
            )
            self.opa_enable_button.setText("Enable OPA462")
            self.opa_enable_button.setEnabled(connected)

    def update_telemetry_health(self):
        if self.last_telemetry_time is None:
            return
        if time.monotonic() - self.last_telemetry_time > TELEMETRY_TIMEOUT_SECONDS:
            self.telemetry_status.setText("Telemetry stale")
            self.telemetry_status.setStyleSheet(badge("", RED))

    # =====================================================
    # SERIAL PORT MANAGEMENT
    # =====================================================

    def is_connected(self):
        return self.serial_port is not None and self.serial_port.is_open

    def refresh_ports(self):
        current_port = self.port_selector.currentData()
        self.port_selector.clear()
        ports = serial.tools.list_ports.comports()
        for port in ports:
            self.port_selector.addItem(f"{port.device} - {port.description}", port.device)
        if current_port:
            index = self.port_selector.findData(current_port)
            if index >= 0:
                self.port_selector.setCurrentIndex(index)
        if not ports:
            self.port_selector.addItem("No ports detected", None)

    def demo_mode_changed(self, state):
        if self.serial_port:
            self.disconnect_serial()
        self.demo_mode = state == Qt.CheckState.Checked.value
        self.port_selector.setEnabled(not self.demo_mode)
        self.refresh_button.setEnabled(not self.demo_mode)
        self.reset_telemetry_display()
        if self.demo_mode:
            self.log_message("Demo mode selected. A simulated controller will be used.")

    def toggle_connection(self):
        if self.is_connected():
            self.disconnect_serial()
        else:
            self.connect_serial()

    def connect_serial(self):
        try:
            if self.demo_mode:
                self.serial_port = DemoDevice()
                self.log_message("Demo controller connected.")
            else:
                port = self.port_selector.currentData()
                if not port:
                    self.log_message("ERROR: No COM port selected.")
                    return
                self.serial_port = serial.Serial(
                    port=port, baudrate=BAUD_RATE, timeout=0, write_timeout=1
                )
                self.log_message(f"Connected to {port}.")

            self.rx_buffer.clear()
            self.reset_telemetry_display()
            self.clear_plot()

            self.connection_status.setText("Connected")
            self.connection_status.setStyleSheet(badge("", GREEN))
            self.connect_button.setText("Disconnect")
            self.port_selector.setEnabled(False)
            self.refresh_button.setEnabled(False)
            self.demo_checkbox.setEnabled(False)
            self.set_connected_controls(True)
            self.update_opa_display()

            # The ESP32 may reset on connect; ask again shortly after.
            self.send_command("GET CONFIG", log=False)
            QTimer.singleShot(1500, lambda: self.send_command("GET CONFIG", log=False))

        except (serial.SerialException, OSError) as error:
            self.log_message(f"CONNECTION ERROR: {error}")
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
        self.connection_status.setStyleSheet(badge("", RED))
        self.connect_button.setText("Connect")
        self.port_selector.setEnabled(not self.demo_mode)
        self.refresh_button.setEnabled(not self.demo_mode)
        self.demo_checkbox.setEnabled(True)
        self.set_connected_controls(False)
        self.opa_enable_button.setEnabled(False)

        self.reset_telemetry_display()
        self.log_message("Disconnected.")

    # =====================================================
    # COMMAND TRANSMISSION
    # =====================================================

    def send_command(self, command, log=True):
        if not self.is_connected():
            if log:
                self.log_message("ERROR: Not connected.")
            return False
        try:
            self.serial_port.write(f"{command}\n".encode("ascii"))
            if log:
                self.log_message(f"TX -> ESP32: {command}")
            return True
        except (serial.SerialException, OSError) as error:
            self.log_message(f"TRANSMISSION ERROR: {error}")
            self.disconnect_serial()
            return False

    def send_dac_command(self):
        self.send_command(str(self.setpoint_slider.value()))

    def send_zero(self):
        self.setpoint_slider.setValue(0)
        self.send_command("0")

    def request_mode(self, mode):
        # Button state is confirmed by telemetry.
        if not self.send_command(f"MODE {mode}"):
            btn = self.active_button if self.device_mode == "ACTIVE" else self.passive_button
            btn.setChecked(True)
            return
        self.update_mode_description(mode)

    def request_opa_enable(self):
        if self.opa_fault_active:
            self.log_message("Enable request blocked: OPA462 fault is still active.")
            return
        if self.send_command("ENABLE"):
            self.opa_enable_button.setEnabled(False)

    def apply_calibration(self):
        cfg = self.device_config or {}
        sent = 0

        def changed(key, value, tol):
            return key not in cfg or abs(cfg[key] - value) > tol

        if changed("vs", self.cal_vs.value(), 5e-5):
            sent += self.send_command(f"SET VS {self.cal_vs.value():.4f}")
        if changed("t_ref", self.cal_tref.value(), 5e-3):
            sent += self.send_command(f"TREF {self.cal_tref.value():.2f}")
        if changed("k", self.cal_k.value(), 5e-5):
            sent += self.send_command(f"SET K {self.cal_k.value():.4f}")
        if changed("slope", self.cal_slope.value(), 5e-8):
            sent += self.send_command(f"SET SLOPE {self.cal_slope.value():.7f}")
        if changed("offset", self.cal_offset.value(), 5e-4):
            sent += self.send_command(f"SET OFFSET {self.cal_offset.value():.3f}")
        if cfg.get("maxcode") != self.cal_maxcode.value():
            sent += self.send_command(f"SET MAXCODE {self.cal_maxcode.value()}")

        if not sent:
            self.log_message("Calibration unchanged; nothing sent.")

    def send_raw_command(self):
        text = self.command_input.text().strip()
        if text and self.send_command(text):
            self.command_input.clear()

    # =====================================================
    # SERIAL DATA RECEPTION
    # =====================================================

    def read_serial(self):
        if not self.is_connected():
            return

        try:
            available = self.serial_port.in_waiting
            if available:
                self.rx_buffer.extend(self.serial_port.read(available))

            while b"\n" in self.rx_buffer:
                raw_line, _, remaining = self.rx_buffer.partition(b"\n")
                self.rx_buffer = bytearray(remaining)
                line = raw_line.decode("utf-8", errors="replace").strip()
                if line:
                    self.process_response(line)

        except (serial.SerialException, OSError) as error:
            self.log_message(f"RECEIVE ERROR: {error}")
            self.disconnect_serial()

        self.update_telemetry_health()

    def process_response(self, line):
        # Telemetry is not logged, avoiding a rapidly growing log.
        if line.startswith("TELEMETRY,"):
            self.process_telemetry(line)
            return

        if line.startswith("CONFIG,"):
            self.process_config(line)
            return

        if line == "OPA462_ENABLED":
            self.log_message("ESP32 accepted OPA462 enable request.")
            return

        if line.startswith("ERROR: OPA462 enable rejected"):
            self.log_message(f"ESP32 rejected enable request: {line}")
            self.update_opa_display()
            return

        self.log_message(f"RX <- ESP32: {line}")

        match = re.search(r"Code:\s*(\d+)\s*\|.*Applied:\s*(\d+)", line)
        if match:
            self.log_message(
                f"Setpoint {match.group(1)} accepted; DAC now at code {match.group(2)}."
            )

    # =====================================================
    # GENERAL
    # =====================================================

    def log_message(self, message):
        stamp = time.strftime("%H:%M:%S")
        self.serial_log.appendPlainText(f"[{stamp}] {message}")

    def closeEvent(self, event):
        self.disconnect_serial()
        event.accept()


if __name__ == "__main__":
    app = QApplication(sys.argv)
    apply_dark_theme(app)

    window = ControllerGUI()
    window.showMaximized()

    sys.exit(app.exec())
