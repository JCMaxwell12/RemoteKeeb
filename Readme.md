# RemoteKeeb ⌨️📡

Remotely type onto any target computer using an ESP32-S3 as a USB hardware keyboard controlled over Bluetooth.

---

## ⚡ Quick Start

### 1. Flash the ESP32-S3

1. Open `server/RemoteKeeb_ESP32.ino` in Arduino IDE.
2. Under **Tools**, set **USB Mode** / **USB Firmware MSC/HID** to `Enabled` / `S2/S3 Native USB`.
3. Upload the sketch and plug the ESP32-S3's **USB** port directly into the target PC.

### 2. Run the Client

1. Install dependencies on your controller PC/macOS/Linux:
```bash
pip install bleak customtkinter

```


2. Launch the app:
```bash
python client.py

```



---

## 🎮 How to Use

1. Click **Connect BLE** to pair with `RemoteKeeb-ESP32`.
2. Enter the password (default: `secret_password`) and click **Authenticate**.
3. Use the app to send keystrokes:
* **Live Typing**: Click the text box and type on your keyboard. Keystrokes, navigation keys, backspaces, and shortcuts (`Ctrl+C`/`V`, `Super ❖`) stream live.
* **Special Buttons**: Use the GUI key buttons for one-click shortcuts (`PrtSc`, `Ins`, `Esc`, `Home`, etc.).
* **Predefined Strings**: Switch tabs, type/paste your text, and press **Confirm & Send** to type entire strings at once.



---

## 💡 LED Indicator Guide

| LED Color | Status | Meaning |
| --- | --- | --- |
| 🔵 **Blinking Blue** | Disconnected | Waiting for client to connect |
| 🟡 **Solid Yellow** | Connected | Connected, awaiting password |
| 🟢 **Solid Green** | Authenticated | Ready to send keystrokes |
| ⚪ **White Flash** | Key Sent | Keystroke injected into target PC |
