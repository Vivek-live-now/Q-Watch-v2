# 007 Q-Watch v2.0 ⌚🕶️

> **Next-Generation Modular Tactical Smartwatch & Cyber-Deck**  
> Successor to [**Q-Watch v1**](https://github.com/Vivek-live-now/Q-Watch) — engineered for the **M5Stack M5StickS3** (**ESP32-S3-PICO-1-N8R8**, 8MB Flash, 8MB PSRAM, 1.14" 135×240 Color IPS, ES8311 I2S Audio + 1W Speaker, MEMS Mic, BMI270 IMU, RX8130 RTC, and IR Transceiver) with modular Top Hat2-Bus + Grove expansion.

> [!NOTE]
> **Phase 1 Active (Zero-Soldering Core Bring-Up):**  
> Runs directly on a stock **M5StickS3** over USB-C using onboard buttons (`BtnA` / `BtnB`), `ST7789P3` color IPS (`M5Canvas` double-buffered), `RX8130` hardware RTC, `M5PM1` battery telemetry, and `BMI270` IMU/pedometer.

---

## ✨ Implemented in Phase 1 (Zero Soldering)

- **4 Color Watch Faces:** Digital Tactical, Analog Dial, Retro Casio LCD, and Tactical 007 HUD (`OP: MISSION READY`)
- **4 Selectable Color Themes:** Cyan, Matrix Green, Tactical Amber, Stealth White (persisted in NVS `Preferences`)
- **Hardware RTC (`RX8130`):** Persistent clock & date with an on-watch `Set Time & Date` editor and `24h / 12h` toggle
- **PMIC Power & Brightness (`M5PM1`):** Live battery percentage, voltage (`V`), charging status, and adjustable IPS brightness
- **Onboard IMU & Pedometer (`BMI270`):** Live Pitch/Roll/Accel/Gyro telemetry screen + background step counter
- **Screen Orientation Flip:** Toggle landscape rotation (`R1` ↔ `R3`) for left/right wrist wear

### Zero-Solder Onboard Controls (`BtnA` & `BtnB`)
*(Onboard `BtnPWR` is reserved by the `M5PM1` PMIC for reset/power/download mode.)*

| Screen | `BtnA` Short | `BtnA` Long | `BtnB` Short | `BtnB` Long |
| :--- | :--- | :--- | :--- | :--- |
| **Watch Face (Home)** | Next Watch Face | Open Menu (`OK`) | Cycle Color Theme | Toggle Screen Dim |
| **Menu** | Move Up | Select Item (`OK`) | Move Down | Back to Home |
| **Battery / PMIC** | Brightness `+` | Back to Menu | Brightness `-` | Back to Menu |
| **IMU Telemetry** | — | Reset Steps | — | Back to Menu |
| **Set Time & Date** | Increment Value | Next Field / Save | Decrement Value | Cancel to Menu |

---

## 🚀 v1 → v2 Hardware Leap

| Subsystem | Q-Watch v1 (Perfboard Build) | Q-Watch v2 (M5StickS3) |
| :--- | :--- | :--- |
| **MCU** | ESP32-S3 SuperMini (4MB Flash / 2MB PSRAM) | **ESP32-S3-PICO-1-N8R8 (8MB Flash / 8MB PSRAM)** |
| **Display** | 1.3" 128×64 Monochrome OLED (SH1106) | **1.14" 135×240 Color IPS TFT (ST7789P3)** |
| **Audio** | Piezo Buzzer (PWM) | **ES8311 24-bit I2S Codec + AW8737 1W Cavity Speaker + MEMS Mic** |
| **IMU & RTC** | MPU-6500 (external) + Software/NTP RTC | **Onboard BMI270 6-Axis IMU + Hardware RX8130 RTC** |
| **Infrared** | External 38kHz IR LED + Receiver | **Onboard IR Transmitter & Receiver** |
| **Expansion** | Point-to-point magnet wire perfboard | **Plug-in Top Hat2-Bus (2.54mm) + Bottom Grove (2.0mm)** |

---

## 📌 Expansion Pin Allocation (`hw_config.h`)

All-digital layout using **9 clean, non-strapping GPIOs** across the top **Hat2-Bus** (`2.54mm`) and bottom **Grove** (`2.0mm`)—avoiding ESP32-S3 strapping pins (`GPIO 0`, `GPIO 3`) and `UART0` (`GPIO 43/44`). Set `-DQWATCH_ENABLE_HAT_ROCKER=1` once the external 3-way rocker is wired.

| Subsystem | Signal | ESP32-S3 GPIO | Connector / Pin | Notes |
| :--- | :--- | :---: | :--- | :--- |
| **MicroSD (SPI)** | `SD_SCK` | `GPIO 5` | Hat2 Pin 2 (Right) | Hardware SPI clock |
| | `SD_CS` | `GPIO 4` | Hat2 Pin 4 (Right) | Chip Select |
| | `SD_MISO` | `GPIO 6` | Hat2 Pin 6 (Right) | Master In Slave Out |
| | `SD_MOSI` | `GPIO 7` | Hat2 Pin 8 (Right) | Master Out Slave In |
| **3-Way Rocker** | `BTN_UP` | `GPIO 1` | Hat2 Pin 7 (Left) | `INPUT_PULLUP`, active-low to `GND` |
| | `BTN_OK` | `GPIO 8` | Hat2 Pin 9 (Left) | `INPUT_PULLUP`, active-low to `GND` |
| | `BTN_DOWN` | `GPIO 2` | Hat2 Pin 14 (Right) | `INPUT_PULLUP`, active-low to `GND` |
| **External I2C** | `EXT_SDA` | `GPIO 9` | Grove Pin 3 (White) | Shared bus: BME280, QMC5883P, MAX30102 |
| | `EXT_SCL` | `GPIO 10` | Grove Pin 4 (Yellow) | Isolated from internal IMU/PMIC I2C |
| **Power** | `3.3V` / `GND` | `3V3_L2` / `GND` | Hat2 Pin 13 / Pin 1 (Left) | Regulated 3.3V rail for MicroSD & 3.3V sensors |

> [!WARNING]
> **Grove Power Rail (`EXT_5V`):** Bottom Grove Pin 2 (Red) outputs **5V** when enabled via `M5.Power.setExtOutput(true)`, **not** 3.3V. Only power breakout boards with an onboard 5V→3.3V regulator from Grove Pin 2; feed raw 3.3V sensors (e.g. bare QMC5883P / 3.3V BME280) from Top Hat **`3V3_L2`** (Pin 13 Left).

---

## 🧭 Remaining Port Roadmap

- Color **Dasai Mochi** Procedural Emote Pet + `BMI270` Physics
- **I2S Polyphonic Chiptune Synth** (`ES8311` + 1W Speaker) & **MEMS Mic Spectrum Visualizer**
- **Onboard IR Transceiver** (`.ir` Flipper/Bruce files + TV-B-Gone)
- **Micro-ELF `.qapp` Loader**, **BLE Air Mouse**, **TinyML Gesture AI**, **Wi-Fi/BLE Recon**, and **Q-Link Android Companion**
- **Hat Hardware Drivers:** MicroSD filesystem, BME280, QMC5883P compass, MAX30102 oximeter

---

## 📂 Current Repository Structure

```text
Q-Watch-v2/
├── .github/workflows/
│   └── platformio.yml        # Automated CI build & firmware binary artifacts
├── include/
│   ├── button_manager.h      # Unified onboard BtnA/BtnB + optional Hat rocker router
│   ├── clock_manager.h       # RX8130 hardware RTC & formatting
│   ├── display_manager.h     # M5Canvas double-buffered UI & 4 watch faces
│   ├── hw_config.h           # M5StickS3 & Hat2/Grove pin definitions
│   ├── imu_manager.h         # BMI270 accel/gyro & step counter
│   ├── power_manager.h       # M5PM1 battery & brightness control
│   └── settings_manager.h    # NVS Preferences persistence
├── src/
│   ├── button_manager.cpp
│   ├── clock_manager.cpp
│   ├── display_manager.cpp
│   ├── imu_manager.cpp
│   ├── main.cpp
│   ├── power_manager.cpp
│   └── settings_manager.cpp
├── platformio.ini            # PlatformIO ESP32-S3 (8MB Flash / PSRAM) configuration
└── .gitignore
```

---

## 🛠️ Quick Bring-Up (PlatformIO)

```bash
pio run -e m5stack-sticks3 -t upload
pio device monitor -b 115200
```

---

## 🤝 Related Project

- **Q-Watch v1 (ESP32-S3 SuperMini + SH1106 OLED):** [Vivek-live-now/Q-Watch](https://github.com/Vivek-live-now/Q-Watch)
