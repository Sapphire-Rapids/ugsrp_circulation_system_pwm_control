import queue
import threading
import time
import tkinter as tk
from tkinter import messagebox, ttk

try:
    import serial
    from serial.tools import list_ports
except ImportError:  # pragma: no cover - depends on local Python environment
    serial = None
    list_ports = None


BAUD_RATE = 115200
MODE_COMMANDS = {
    "Manual": "MANUAL",
    "Blood": "BLOOD",
    "Digestive": "GI",
    "Kidney": "KIDNEY",
}
MODE_LABELS = {value: key for key, value in MODE_COMMANDS.items()}
MODE_DEFAULT_FREQ = {
    "Manual": "1.20",
    "Blood": "1.20",
    "Digestive": "0.05",
    "Kidney": "0.10",
}


class FanControlApp(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title("Arduino Pump PWM5 Control")
        self.geometry("620x690")
        self.minsize(560, 620)

        self.serial_port = None
        self.reader_thread = None
        self.stop_reader = threading.Event()
        self.inbox = queue.Queue()
        self.pending_send_job = None
        self.status_poll_job = None
        self.quiet_status_polls = 0
        self.syncing_from_device = False

        self.port_var = tk.StringVar()
        self.speed_var = tk.IntVar(value=0)
        self.mode_var = tk.StringVar(value="Manual")
        self.limit_var = tk.IntVar(value=80)
        self.freq_var = tk.StringVar(value="1.20")
        self.rpm_var = tk.StringVar(value="RPM: --")
        self.status_var = tk.StringVar(value="Disconnected")
        self.autosend_var = tk.BooleanVar(value=True)

        self._build_ui()
        self.refresh_ports()
        self.after(80, self.process_inbox)
        self.protocol("WM_DELETE_WINDOW", self.on_close)

    def _build_ui(self):
        outer = ttk.Frame(self, padding=16)
        outer.pack(fill="both", expand=True)
        outer.columnconfigure(0, weight=1)
        outer.rowconfigure(5, weight=1)

        connection = ttk.LabelFrame(outer, text="Connection", padding=12)
        connection.grid(row=0, column=0, sticky="ew")
        connection.columnconfigure(1, weight=1)

        ttk.Label(connection, text="Serial port").grid(row=0, column=0, sticky="w")
        self.port_combo = ttk.Combobox(
            connection, textvariable=self.port_var, state="readonly", width=34
        )
        self.port_combo.grid(row=0, column=1, sticky="ew", padx=(10, 8))

        ttk.Button(connection, text="Refresh", command=self.refresh_ports).grid(
            row=0, column=2, padx=(0, 8)
        )
        self.connect_button = ttk.Button(
            connection, text="Connect", command=self.toggle_connection
        )
        self.connect_button.grid(row=0, column=3)

        ttk.Label(connection, textvariable=self.status_var).grid(
            row=1, column=0, columnspan=4, sticky="w", pady=(10, 0)
        )

        controls = ttk.LabelFrame(outer, text="Manual PWM", padding=12)
        controls.grid(row=1, column=0, sticky="ew", pady=(14, 0))
        controls.columnconfigure(0, weight=1)

        self.speed_label = ttk.Label(controls, text="0%", font=("Segoe UI", 22, "bold"))
        self.speed_label.grid(row=0, column=0, sticky="w")

        self.speed_slider = ttk.Scale(
            controls,
            from_=0,
            to=100,
            orient="horizontal",
            command=self.on_slider_changed,
        )
        self.speed_slider.set(0)
        self.speed_slider.grid(row=1, column=0, sticky="ew", pady=(8, 6))

        entry_row = ttk.Frame(controls)
        entry_row.grid(row=2, column=0, sticky="ew")
        entry_row.columnconfigure(5, weight=1)

        ttk.Button(entry_row, text="Off", command=lambda: self.set_speed(0)).grid(
            row=0, column=0, padx=(0, 6)
        )
        ttk.Button(entry_row, text="25%", command=lambda: self.set_speed(25)).grid(
            row=0, column=1, padx=6
        )
        ttk.Button(entry_row, text="50%", command=lambda: self.set_speed(50)).grid(
            row=0, column=2, padx=6
        )
        ttk.Button(entry_row, text="75%", command=lambda: self.set_speed(75)).grid(
            row=0, column=3, padx=6
        )
        ttk.Button(entry_row, text="Max", command=lambda: self.set_speed(100)).grid(
            row=0, column=4, padx=6
        )

        ttk.Checkbutton(
            entry_row, text="Auto send", variable=self.autosend_var
        ).grid(row=0, column=5, sticky="e", padx=(12, 0))
        ttk.Button(entry_row, text="Send", command=self.send_current_speed).grid(
            row=0, column=6, sticky="e", padx=(8, 0)
        )

        pulse = ttk.LabelFrame(outer, text="Pulse mode", padding=12)
        pulse.grid(row=2, column=0, sticky="ew", pady=(14, 0))
        pulse.columnconfigure(1, weight=1)

        ttk.Label(pulse, text="Mode").grid(row=0, column=0, sticky="w")
        self.mode_combo = ttk.Combobox(
            pulse,
            textvariable=self.mode_var,
            state="readonly",
            values=list(MODE_COMMANDS.keys()),
            width=16,
        )
        self.mode_combo.grid(row=0, column=1, sticky="w", padx=(10, 0))
        self.mode_combo.bind("<<ComboboxSelected>>", self.on_mode_selected)

        self.limit_label = ttk.Label(pulse, text="PWM limit: 80%")
        self.limit_label.grid(row=1, column=0, sticky="w", pady=(12, 0))
        self.limit_slider = ttk.Scale(
            pulse,
            from_=0,
            to=100,
            orient="horizontal",
            command=self.on_limit_changed,
        )
        self.limit_slider.set(80)
        self.limit_slider.grid(row=1, column=1, columnspan=3, sticky="ew", padx=(10, 0), pady=(12, 0))

        ttk.Label(pulse, text="Frequency (Hz)").grid(row=2, column=0, sticky="w", pady=(12, 0))
        self.freq_spin = ttk.Spinbox(
            pulse,
            from_=0.01,
            to=5.00,
            increment=0.01,
            textvariable=self.freq_var,
            width=10,
            format="%.2f",
        )
        self.freq_spin.grid(row=2, column=1, sticky="w", padx=(10, 0), pady=(12, 0))
        ttk.Button(pulse, text="Apply", command=self.apply_pulse_settings).grid(
            row=2, column=2, sticky="w", padx=(12, 0), pady=(12, 0)
        )

        command_row = ttk.Frame(outer)
        command_row.grid(row=4, column=0, sticky="ew", pady=(14, 8))
        ttk.Button(command_row, text="Read status", command=self.request_status).pack(
            side="left"
        )
        ttk.Button(command_row, text="Clear log", command=self.clear_log).pack(
            side="left", padx=(8, 0)
        )

        feedback = ttk.LabelFrame(outer, text="Tach feedback", padding=12)
        feedback.grid(row=3, column=0, sticky="ew", pady=(14, 0))
        feedback.columnconfigure(0, weight=1)

        self.rpm_label = ttk.Label(
            feedback, textvariable=self.rpm_var, font=("Segoe UI", 22, "bold")
        )
        self.rpm_label.grid(row=0, column=0, sticky="w")
        ttk.Label(feedback, text="A0 tach input, 2 pulses per revolution").grid(
            row=1, column=0, sticky="w", pady=(4, 0)
        )

        log_frame = ttk.LabelFrame(outer, text="Serial log", padding=8)
        log_frame.grid(row=5, column=0, sticky="nsew")
        log_frame.columnconfigure(0, weight=1)
        log_frame.rowconfigure(0, weight=1)

        self.log = tk.Text(log_frame, height=10, wrap="word", state="disabled")
        self.log.grid(row=0, column=0, sticky="nsew")
        scrollbar = ttk.Scrollbar(log_frame, orient="vertical", command=self.log.yview)
        scrollbar.grid(row=0, column=1, sticky="ns")
        self.log.configure(yscrollcommand=scrollbar.set)

    def refresh_ports(self):
        if serial is None:
            messagebox.showerror(
                "Missing dependency",
                "pyserial is not installed. Run: python -m pip install pyserial",
            )
            return

        ports = [port.device for port in list_ports.comports()]
        self.port_combo["values"] = ports
        if ports and not self.port_var.get():
            self.port_var.set(ports[0])
        if not ports:
            self.port_var.set("")
            self.write_log("No serial ports found.")

    def toggle_connection(self):
        if self.serial_port and self.serial_port.is_open:
            self.disconnect()
        else:
            self.connect()

    def connect(self):
        port = self.port_var.get().strip()
        if not port:
            messagebox.showwarning("No port selected", "Select an Arduino serial port.")
            return

        try:
            self.serial_port = serial.Serial(port, BAUD_RATE, timeout=0.1)
            time.sleep(2.0)
        except serial.SerialException as exc:
            messagebox.showerror("Connection failed", str(exc))
            self.serial_port = None
            return

        self.stop_reader.clear()
        self.reader_thread = threading.Thread(target=self.read_serial, daemon=True)
        self.reader_thread.start()

        self.connect_button.configure(text="Disconnect")
        self.status_var.set(f"Connected to {port} at {BAUD_RATE} baud")
        self.write_log(f"Connected to {port}")
        self.request_status()
        self.schedule_status_poll()

    def disconnect(self):
        self.cancel_status_poll()
        self.stop_reader.set()
        if self.reader_thread and self.reader_thread.is_alive():
            self.reader_thread.join(timeout=0.6)
        self.reader_thread = None

        if self.serial_port:
            try:
                self.serial_port.close()
            except serial.SerialException:
                pass
        self.serial_port = None

        self.connect_button.configure(text="Connect")
        self.status_var.set("Disconnected")
        self.rpm_var.set("RPM: --")
        self.write_log("Disconnected")

    def read_serial(self):
        while not self.stop_reader.is_set():
            port = self.serial_port
            if not port or not port.is_open:
                break
            try:
                line = port.readline().decode("utf-8", errors="replace").strip()
            except serial.SerialException as exc:
                self.inbox.put(("error", str(exc)))
                break
            if line:
                self.inbox.put(("line", line))

    def process_inbox(self):
        try:
            while True:
                kind, value = self.inbox.get_nowait()
                if kind == "line":
                    if value.startswith("STATUS ") and self.quiet_status_polls > 0:
                        self.quiet_status_polls -= 1
                    else:
                        self.write_log(f"< {value}")
                    self.update_feedback_from_reply(value)
                elif kind == "error":
                    self.write_log(f"Serial error: {value}")
                    self.disconnect()
        except queue.Empty:
            pass
        self.after(80, self.process_inbox)

    def extract_int_after(self, text, marker):
        if marker not in text:
            return None

        tail = text.split(marker, 1)[1]
        number = ""
        for char in tail:
            if char.isdigit():
                number += char
            else:
                break
        if not number:
            return None
        return int(number)

    def extract_token_after(self, text, marker):
        if marker not in text:
            return None
        tail = text.split(marker, 1)[1].strip()
        if not tail:
            return None
        return tail.split()[0]

    def update_feedback_from_reply(self, text):
        speed = self.extract_int_after(text, "speed=")
        if speed is not None:
            speed = max(0, min(100, speed))
            self.syncing_from_device = True
            self.speed_slider.set(speed)
            self.speed_var.set(speed)
            self.speed_label.configure(text=f"{speed}%")
            self.syncing_from_device = False

        rpm = self.extract_int_after(text, "rpm=")
        if rpm is not None:
            self.rpm_var.set(f"RPM: {rpm}")

        mode = self.extract_token_after(text, "mode=")
        if mode in MODE_LABELS:
            self.mode_var.set(MODE_LABELS[mode])

        limit = self.extract_int_after(text, "limit=")
        if limit is not None:
            limit = max(0, min(100, limit))
            self.limit_var.set(limit)
            self.limit_slider.set(limit)
            self.limit_label.configure(text=f"PWM limit: {limit}%")

        freq_mhz = self.extract_int_after(text, "freq_mHz=")
        if freq_mhz is not None:
            self.freq_var.set(f"{freq_mhz / 1000:.2f}")

    def on_slider_changed(self, value):
        speed = int(round(float(value)))
        self.speed_var.set(speed)
        self.speed_label.configure(text=f"{speed}%")

        if self.syncing_from_device:
            return

        if self.autosend_var.get():
            if self.pending_send_job is not None:
                self.after_cancel(self.pending_send_job)
            self.pending_send_job = self.after(120, self.send_current_speed)

    def set_speed(self, speed):
        self.speed_slider.set(speed)
        self.speed_var.set(speed)
        self.speed_label.configure(text=f"{speed}%")
        if self.autosend_var.get():
            self.send_current_speed()

    def send_current_speed(self):
        self.pending_send_job = None
        speed = max(0, min(100, int(self.speed_var.get())))
        self.send_command(f"SET {speed}")

    def on_mode_selected(self, _event=None):
        default_freq = MODE_DEFAULT_FREQ.get(self.mode_var.get())
        if default_freq is not None:
            self.freq_var.set(default_freq)

    def on_limit_changed(self, value):
        limit = int(round(float(value)))
        self.limit_var.set(limit)
        self.limit_label.configure(text=f"PWM limit: {limit}%")

    def apply_pulse_settings(self):
        mode_command = MODE_COMMANDS.get(self.mode_var.get(), "MANUAL")
        try:
            frequency = float(self.freq_var.get())
        except ValueError:
            messagebox.showwarning("Invalid frequency", "Frequency must be a number from 0.01 to 5.00 Hz.")
            return

        frequency = max(0.01, min(5.0, frequency))
        self.freq_var.set(f"{frequency:.2f}")
        limit = max(0, min(100, int(self.limit_var.get())))

        self.send_command(f"MODE {mode_command}")
        self.send_command(f"LIMIT {limit}")
        self.send_command(f"FREQ {frequency:.2f}")

    def request_status(self):
        self.send_command("STATUS")

    def schedule_status_poll(self):
        if self.status_poll_job is None:
            self.status_poll_job = self.after(1000, self.poll_status)

    def cancel_status_poll(self):
        if self.status_poll_job is not None:
            self.after_cancel(self.status_poll_job)
            self.status_poll_job = None

    def poll_status(self):
        self.status_poll_job = None
        if self.serial_port and self.serial_port.is_open:
            self.quiet_status_polls += 1
            self.send_command("STATUS", log_command=False)
            self.schedule_status_poll()

    def send_command(self, command, log_command=True):
        if not self.serial_port or not self.serial_port.is_open:
            self.write_log("Not connected.")
            return

        try:
            self.serial_port.write((command + "\n").encode("ascii"))
            self.serial_port.flush()
            if log_command:
                self.write_log(f"> {command}")
        except serial.SerialException as exc:
            self.write_log(f"Serial write failed: {exc}")
            self.disconnect()

    def write_log(self, text):
        self.log.configure(state="normal")
        self.log.insert("end", text + "\n")
        self.log.see("end")
        self.log.configure(state="disabled")

    def clear_log(self):
        self.log.configure(state="normal")
        self.log.delete("1.0", "end")
        self.log.configure(state="disabled")

    def on_close(self):
        if self.serial_port and self.serial_port.is_open:
            self.send_command("SET 0")
            self.disconnect()
        self.destroy()


if __name__ == "__main__":
    app = FanControlApp()
    app.mainloop()
