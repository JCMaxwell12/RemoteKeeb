import asyncio
import threading
import customtkinter as ctk
from tkinter import messagebox
from bleak import BleakClient, BleakScanner

ctk.set_appearance_mode("Dark")
ctk.set_default_color_theme("blue")

DEVICE_NAME = "RemoteKeeb-ESP32"
SERVICE_UUID = "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
CHAR_RX_UUID = "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
CHAR_TX_UUID = "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

# Mapping Tkinter event keysyms to protocol key names
KEYSYM_MAP = {
    "BackSpace": "BACKSPACE",
    "Return": "ENTER",
    "Tab": "TAB",
    "Escape": "ESC",
    "Delete": "DELETE",
    "Insert": "INS",
    "Up": "UP",
    "Down": "DOWN",
    "Left": "LEFT",
    "Right": "RIGHT",
    "Home": "HOME",
    "End": "END",
    "Prior": "PGUP",       # Tkinter keysym for Page Up
    "Page_Up": "PGUP",
    "Next": "PGDN",        # Tkinter keysym for Page Down
    "Page_Down": "PGDN",
    "Print": "PRTSC",
    "Super_L": "SUPER",
    "Super_R": "SUPER",
    "Win_L": "SUPER",
    "Win_R": "SUPER",
}

class RemoteKeebApp(ctk.CTk):
    def __init__(self):
        super().__init__()

        self.title("Remote Keeb Client")
        self.geometry("520x570")
        self.resizable(False, False)

        self.client: BleakClient = None
        self.is_connected = False
        self.is_authenticated = False

        self.loop = asyncio.new_event_loop()
        self.async_thread = threading.Thread(target=self._run_async_loop, daemon=True)
        self.async_thread.start()

        self.create_widgets()
        self.protocol("WM_DELETE_WINDOW", self.on_close)

    def _run_async_loop(self):
        asyncio.set_event_loop(self.loop)
        self.loop.run_forever()

    def create_widgets(self):
        # Connection Frame
        conn_frame = ctk.CTkFrame(self)
        conn_frame.pack(padx=20, pady=10, fill="x")

        self.status_label = ctk.CTkLabel(conn_frame, text="Status: Disconnected", text_color="orange")
        self.status_label.pack(side="left", padx=10, pady=10)

        self.connect_btn = ctk.CTkButton(conn_frame, text="Connect BLE", command=self.toggle_connection)
        self.connect_btn.pack(side="right", padx=10, pady=10)

        # Auth Frame
        auth_frame = ctk.CTkFrame(self)
        auth_frame.pack(padx=20, pady=5, fill="x")

        ctk.CTkLabel(auth_frame, text="Password:").pack(side="left", padx=10, pady=10)
        self.pwd_entry = ctk.CTkEntry(auth_frame, show="*")
        self.pwd_entry.insert(0, "secret_password")
        self.pwd_entry.pack(side="left", padx=10, pady=10, expand=True, fill="x")

        self.auth_btn = ctk.CTkButton(auth_frame, text="Authenticate", command=self.authenticate)
        self.auth_btn.pack(side="right", padx=10, pady=10)

        # Tabview
        type_frame = ctk.CTkTabview(self, width=480, height=390)
        type_frame.pack(padx=20, pady=10)

        tab_live = type_frame.add("Live Typing")
        tab_preset = type_frame.add("Predefined Strings")

        # Live Typing Tab
        ctk.CTkLabel(tab_live, text="Type below or click special keys:").pack(anchor="w", padx=10, pady=2)
        self.live_text = ctk.CTkTextbox(tab_live, width=450, height=110)
        self.live_text.pack(padx=10, pady=5)
        
        # Intercept Special Keys & Character entry
        self.live_text.bind("<KeyPress>", self.on_key_press)

        # Row 1: Basic Editing Keys
        btn_frame1 = ctk.CTkFrame(tab_live)
        btn_frame1.pack(padx=10, pady=3, fill="x")

        row1_keys = [
            ("Backspace", "BACKSPACE"), ("Enter", "ENTER"), ("Tab", "TAB"), 
            ("Esc", "ESC"), ("Delete", "DELETE"), ("Ins", "INS")
        ]
        for label, cmd in row1_keys:
            btn = ctk.CTkButton(btn_frame1, text=label, width=65, command=lambda c=cmd: self.send_special_key(c))
            btn.pack(side="left", padx=3, pady=4)

        # Row 2: Navigation & System Keys
        btn_frame2 = ctk.CTkFrame(tab_live)
        btn_frame2.pack(padx=10, pady=3, fill="x")

        row2_keys = [
            ("Home", "HOME"), ("End", "END"), ("PgUp", "PGUP"), 
            ("PgDn", "PGDN"), ("PrtSc", "PRTSC"), ("Super ❖", "SUPER")
        ]
        for label, cmd in row2_keys:
            btn = ctk.CTkButton(btn_frame2, text=label, width=65, command=lambda c=cmd: self.send_special_key(c))
            btn.pack(side="left", padx=3, pady=4)

        # Row 3: Arrows & Shortcuts Bar
        btn_frame3 = ctk.CTkFrame(tab_live)
        btn_frame3.pack(padx=10, pady=3, fill="x")

        row3_keys = [
            ("▲", "UP"), ("▼", "DOWN"), ("◄", "LEFT"), ("►", "RIGHT"),
            ("Ctrl+C", "CTRL_C"), ("Ctrl+V", "CTRL_V")
        ]
        for label, cmd in row3_keys:
            btn = ctk.CTkButton(btn_frame3, text=label, width=65, command=lambda c=cmd: self.send_special_key(c))
            btn.pack(side="left", padx=3, pady=4)

        # Preset Tab
        ctk.CTkLabel(tab_preset, text="Preset String to Send & Confirm:").pack(anchor="w", padx=10, pady=5)
        self.preset_entry = ctk.CTkEntry(tab_preset, width=450)
        self.preset_entry.pack(padx=10, pady=10)

        self.send_preset_btn = ctk.CTkButton(tab_preset, text="Confirm & Send Preset", command=self.send_preset)
        self.send_preset_btn.pack(padx=10, pady=15)

    def run_coro(self, coro):
        return asyncio.run_coroutine_threadsafe(coro, self.loop)

    def toggle_connection(self):
        if not self.is_connected:
            self.status_label.configure(text="Status: Scanning...", text_color="yellow")
            self.connect_btn.configure(state="disabled")
            self.run_coro(self._async_connect())
        else:
            self.run_coro(self._async_disconnect())

    async def _async_connect(self):
        try:
            device = await BleakScanner.find_device_by_name(DEVICE_NAME, timeout=5.0)
            if not device:
                self.after(0, lambda: messagebox.showerror("Error", f"Device '{DEVICE_NAME}' not found."))
                self.after(0, self._update_conn_ui, False)
                return

            self.client = BleakClient(device)
            await self.client.connect()
            await self.client.start_notify(CHAR_TX_UUID, self._notification_handler)

            self.is_connected = True
            self.after(0, self._update_conn_ui, True)
        except Exception as e:
            self.is_connected = False
            self.after(0, lambda: messagebox.showerror("Connection Error", str(e)))
            self.after(0, self._update_conn_ui, False)

    async def _async_disconnect(self):
        if self.client and self.client.is_connected:
            await self.client.disconnect()
        self.is_connected = False
        self.is_authenticated = False
        self.after(0, self._update_conn_ui, False)

    def _update_conn_ui(self, connected: bool):
        self.connect_btn.configure(state="normal")
        if connected:
            self.status_label.configure(text="Status: Connected", text_color="cyan")
            self.connect_btn.configure(text="Disconnect")
        else:
            self.status_label.configure(text="Status: Disconnected", text_color="orange")
            self.connect_btn.configure(text="Connect BLE")

    def _notification_handler(self, sender, data: bytearray):
        message = data.decode("utf-8").strip()
        if message == "AUTH:OK":
            self.is_authenticated = True
            self.after(0, lambda: self.status_label.configure(text="Status: Authenticated", text_color="lightgreen"))
        elif message == "AUTH:FAIL":
            self.is_authenticated = False
            self.after(0, lambda: messagebox.showerror("Auth Error", "Invalid password."))

    def authenticate(self):
        if not self.is_connected:
            messagebox.showwarning("Warning", "Connect via BLE first!")
            return
        pwd = self.pwd_entry.get()
        self.run_coro(self.client.write_gatt_char(CHAR_RX_UUID, f"AUTH:{pwd}".encode("utf-8")))

    def send_special_key(self, key_cmd: str):
        if not self.is_connected or not self.is_authenticated:
            return
        self.run_coro(self.client.write_gatt_char(CHAR_RX_UUID, f"KEY:{key_cmd}".encode("utf-8")))

    def on_key_press(self, event):
        if not self.is_connected or not self.is_authenticated:
            return

        # Check if special key was pressed on physical keyboard
        if event.keysym in KEYSYM_MAP:
            self.send_special_key(KEYSYM_MAP[event.keysym])
            return

        # Regular printable character entry
        if event.char and event.char.isprintable():
            self.run_coro(self.client.write_gatt_char(CHAR_RX_UUID, f"LIVE:{event.char}".encode("utf-8")))

    def send_preset(self):
        if not self.is_connected or not self.is_authenticated:
            messagebox.showwarning("Warning", "Must be connected and authenticated!")
            return

        text = self.preset_entry.get()
        if not text:
            return

        if messagebox.askyesno("Confirm Preset", f"Send and type the following string?\n\n'{text}'"):
            self.run_coro(self.client.write_gatt_char(CHAR_RX_UUID, f"PRESET:{text}".encode("utf-8")))

    def on_close(self):
        if self.is_connected:
            self.run_coro(self._async_disconnect())
        self.loop.call_soon_threadsafe(self.loop.stop)
        self.destroy()

if __name__ == "__main__":
    app = RemoteKeebApp()
    app.mainloop()
