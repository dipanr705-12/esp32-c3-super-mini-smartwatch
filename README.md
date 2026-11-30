# ESP32-C3 Super Mini Smartwatch

A fully-featured DIY smartwatch simulation built on the **ESP32-C3 Super Mini** — running live in the browser via Velxio.

## 🔴 Live Simulation

> **▶ [Open Live Simulation on Velxio](https://velxio.dev/project/d0a07f90-8ff8-46ab-bccc-09266cdaf31e)**

No hardware needed — click the link, hit **Run**, and the smartwatch boots instantly in your browser.

---

## Features

| Feature | Details |
|---|---|
| ⏱ Clock | DS1307 RTC with 12H/24H toggle, NTP Wi-Fi sync |
| 🎵 Music Player | 3 chiptune tracks with animated visualizer |
| 🎮 Snake | Classic snake game on the OLED |
| ⚡ Reaction Test | Measure your reaction time in ms |
| 🎲 Digital Dice | Animated dice roller |
| 📶 Wi-Fi | Connects to Wokwi-GUEST, syncs time via NTP |
| 🔵 Bluetooth LE | BLE companion display (simulated via Serial) |
| 🔋 Battery Monitor | Live ADC voltage/percentage via potentiometer |
| ⚙️ Settings | 12H/24H, sound on/off, screen sleep timeout |
| 💤 Screen Sleep | Auto-sleep + wake on any button press |

---

## Hardware / Simulation Components

| Component | Pin |
|---|---|
| SSD1306 OLED 128×64 (I2C, 0x3C) | SDA=GPIO6, SCL=GPIO7 |
| DS1307 RTC (I2C, 0x68) | SDA=GPIO6, SCL=GPIO7 |
| Piezo Buzzer | GPIO1 |
| Potentiometer (battery sim) | GPIO0 (ADC) |
| Button UP / BACK (blue) | GPIO3 |
| Button SELECT / OK (green) | GPIO4 |
| Button DOWN (red) | GPIO5 |
| Button TOUCH / WAKE (yellow) | GPIO10 |

---

## Controls

| Button | Action |
|---|---|
| **SELECT** or **TOUCH** | Open menu / confirm |
| **UP** | Scroll up / go back |
| **DOWN** | Scroll down / next |
| **Snake** | UP=↑ DOWN=↓ TOUCH=← SELECT=→ |

---

## Project Files

| File | Description |
|---|---|
| `sketch.ino` | Full Arduino C++ firmware |
| `diagram.json` | Wokwi circuit diagram (ESP32-C3 Super Mini) |
| `libraries.txt` | Required Arduino libraries |

---

## Libraries Required

```
Adafruit SSD1306
Adafruit GFX Library
RTClib
```

---

## Run Locally (Wokwi CLI or Arduino IDE)

1. Install the libraries above via Arduino Library Manager
2. Open `sketch.ino` in Arduino IDE
3. Set board to **ESP32C3 Dev Module** (or Super Mini variant)
4. Enable **USB CDC On Boot**
5. Flash and run!

---

## Simulated on

[![Velxio](https://img.shields.io/badge/Velxio-Live%20Simulation-blue?style=for-the-badge)](https://velxio.dev/project/d0a07f90-8ff8-46ab-bccc-09266cdaf31e)
[![ESP32-C3](https://img.shields.io/badge/ESP32--C3-Super%20Mini-red?style=for-the-badge)](https://www.espressif.com/en/products/socs/esp32-c3)
[![Arduino](https://img.shields.io/badge/Arduino-C%2B%2B-teal?style=for-the-badge&logo=arduino)](https://arduino.cc)

---

*Built with Antigravity AI · Velxio Simulation · ESP32-C3 Super Mini*
