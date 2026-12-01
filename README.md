# ESP32-C3 Super Mini Smartwatch v2.0

A fully-featured DIY smartwatch simulation built on the **ESP32-C3 Super Mini** — running live in the browser via Velxio with **MicroSD card storage** and a **Capacitive Touch Sensor (OK/Enter)**.

## 🔴 Live Simulation

> **▶ [Open Live Simulation on Velxio](https://velxio.dev/project/d0a07f90-8ff8-46ab-bccc-09266cdaf31e)**

No hardware needed — click the link, hit **Run**, and the smartwatch boots instantly in your browser!

---

## 📸 Screenshots (Live on Velxio)

### Full Circuit & Watch Home (`SD:OK`)
![ESP32-C3 Smartwatch Circuit and Home Screen on Velxio](images/velxio-circuit-home.png)

### MicroSD Card Storage (`MOUNTED`)
![MicroSD Card Storage Screen on Velxio](images/velxio-sd-storage.png)

### Snake Mini Game
![Snake Game on Velxio OLED](images/velxio-snake-game.png)

---

## What's New in v2.0

- 💾 **MicroSD Card Storage (SPI)**: Formatted storage screen showing Total, Used, and Free space with usage bar. Auto-logs gameplay events, high scores, and boot times to `/watch_log.txt`.
- 👆 **TTP223 Touch Sensor (OK/Enter)**: Dedicated touch input configured on GPIO10 as the primary confirm/select button.

---

## Features

| Feature | Details |
|---|---|
| ⏱ Clock | DS1307 RTC with 12H/24H toggle, NTP Wi-Fi sync |
| 💾 Storage | Live MicroSD card usage monitor & event logging |
| 🎵 Music Player | 3 chiptune tracks with animated visualizer |
| 🎮 Snake | Classic snake game with score logging |
| ⚡ Reaction Test | Measure reaction time in ms & record personal bests |
| 🎲 Digital Dice | Animated 3D-styled pip dice roller |
| 📶 Wi-Fi | Connects to network, syncs RTC time via NTP |
| 🔵 Bluetooth LE | BLE companion interface (simulated via Serial) |
| 🔋 Battery Monitor | Live ADC voltage/percentage via potentiometer/divider |
| ⚙️ Settings | 12H/24H toggle, sound on/off, screen sleep timeout |
| 💤 Screen Sleep | Auto-sleep + wake on touch or any button press |

---

## Hardware / Simulation Pinout

| Component | ESP32-C3 Super Mini Pin | Notes |
|---|---|---|
| SSD1306 OLED (128×64) | SDA=`GPIO6`, SCL=`GPIO7` | I2C (0x3C) |
| DS1307 RTC | SDA=`GPIO6`, SCL=`GPIO7` | I2C (0x68) |
| MicroSD Card Module | CS=`GPIO2`, MOSI=`GPIO8`, MISO=`GPIO20`, SCK=`GPIO21` | SPI Bus |
| TTP223 Touch Sensor | `GPIO10` | Primary **OK / ENTER** button |
| Piezo Buzzer | `GPIO1` | Tones & audio alerts |
| Battery Monitor (Pot) | `GPIO0` (ADC) | Simulates 3.0V–4.2V Li-Po level |
| Button UP / BACK | `GPIO3` | Pullup to GND |
| Button SELECT / RIGHT | `GPIO4` | Pullup to GND |
| Button DOWN | `GPIO5` | Pullup to GND |

---

## Controls

| Input | Action |
|---|---|
| **TOUCH SENSOR** | **OK / Enter / Confirm / Wake Screen** |
| **UP** | Scroll Up / Back |
| **DOWN** | Scroll Down / Next |
| **SELECT** | Secondary Enter / Right (Snake) |
| **Snake Game** | UP = ↑, DOWN = ↓, TOUCH = ←, SELECT = → |

---

## Libraries Required

```
Adafruit SSD1306
Adafruit GFX Library
RTClib
SD (ESP32 Built-in)
SPI (ESP32 Built-in)
Wire (ESP32 Built-in)
WiFi (ESP32 Built-in)
```

---

*Built with Antigravity AI · Velxio Simulation · ESP32-C3 Super Mini*
