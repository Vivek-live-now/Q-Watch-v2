# 007 Q-Watch v2.0 ⌚🕶️

> **Authentic Q-Watch Architecture Ported to the M5Stack M5StickS3**  
> Built directly on the full [**Q-Watch v1**](https://github.com/Vivek-live-now/Q-Watch) codebase (`qapp_loader`, `Q-Link` BLE/Wi-Fi Android Companion, `PowerManager`, `IREngine`, `MochiPet`, `PolySynth`, `GestureAi`, `AirMouse`, `WirelessRecon`, `AnimEngine`, `FileManager`, and `SensorManager`), adapted through a clean Hardware Abstraction Layer (HAL) for **M5StickS3** (`ESP32-S3-PICO-1-N8R8`, 8MB Flash, 8MB PSRAM, `ST7789P3` 135×240 Color IPS, `ES8311` 1W I2S Speaker, `BMI270` IMU, `RX8130` RTC, `M5PM1` PMIC, and onboard IR TX/RX).

---

## 🏗️ Strategic Port Architecture (`Q-Watch` Core → `M5StickS3` HAL)

Every core mechanism from **Q-Watch v1** is preserved intact; only the hardware drivers are adapted for M5StickS3:

| Subsystem | Original Q-Watch Mechanism (Preserved) | M5StickS3 v2 HAL Adaptation |
| :--- | :--- | :--- |
| **Display & Mirroring** | `U8g2` 128×64 1-bit `1024B` buffer, SIMD transitions, `Q-Link` streaming | `U8G2_M5STICK_VIRTUAL` blits to `240×135` `ST7789P3` IPS (`M5Canvas`) + virtual RGB LED bezel dot |
| **Micro-ELF `.qapp` Engine** | `QAppLoader` + `QWatchAPI` C-ABI + all 10 `apps/` binaries & games | Runs natively on 8MB Flash / 8MB PSRAM via `btnManager` & virtual framebuffer |
| **Q-Link Companion** | BLE GATT (`FE50..FE54`) + WebSocket/HTTP + 32B telemetry + `.qapp`/`.anim` sideload | 100% compatible with the existing **Q-Link Android Jetpack Compose app** |
| **Power Management** | 4 `PowerProfile`s, DVFS CPU scaling, Light/Deep Sleep, Eco cuts, Runtime HUD | Reads `M5PM1` (`M5.Power`), guards sleep holds for M5StickS3 buttons |
| **Infrared (`IREngine`)** | Flipper/Bruce `.ir` files, 67-brand TV-B-Gone, IR capture/cloning, IR Lab | Uses onboard `IR_TX` (`GPIO 46`) & `IR_RX` (`GPIO 42`); auto-mutes `M5.Speaker` during RX |
| **Audio (`SoundManager` / `PolySynth`)** | 4-channel synth, Beat Maker, Jukebox, Morse, Sound Styles | Routes hardware tone output to `M5.Speaker` (`ES8311` 1W I2S cavity speaker) |
| **Sensors & Motion** | Madgwick fusion, `GestureAi`, `AirMouse`, `MochiPet`, `Pedometer`, `Wireframe3D` | Uses onboard `BMI270` (`M5.Imu`) automatically; probes Grove I2C for BME280/Mag/MAX30102 |
| **Clock & RTC** | SNTP sync, 12 Timezones, Manual Time Set, Stopwatch, Timer, Alarms | Syncs bidirectionally with onboard `RX8130` hardware RTC (`M5.Rtc`) |
| **Inputs (`ButtonManager`)** | Short, Long, Repeat, Double-Tap, Combos, `Q-Link` remote injection | Zero-solder `M5.BtnA` / `M5.BtnB` mapping (or Top Hat 3-way rocker via `QWATCH_ENABLE_HAT_ROCKER=1`) |

---

## 🎮 Zero-Solder Onboard Controls (`M5.BtnA` & `M5.BtnB`)

*(Onboard `BtnPWR` is reserved by the `M5PM1` PMIC for reset/power/download mode.)*

| Physical Action | Logical Q-Watch Event |
| :--- | :--- |
| **`BtnA` Short Press** | `BTN_ID_UP` (`SHORT_PRESS`) |
| **`BtnA` Long Hold (550 ms)** | `BTN_ID_OK` (`SHORT_PRESS`) |
| **`BtnB` Short Press** | `BTN_ID_DN` (`SHORT_PRESS`) |
| **`BtnB` Long Hold (550 ms)** | `BTN_ID_CANCEL` (`SHORT_PRESS`) |
| **Hold `BtnB` + Click `BtnA`** | `COMBO_EVT_CANCEL_OK` |

---

## 📌 Expansion Pin Allocation (`hw_config.h`)

All-digital layout using **9 clean, non-strapping GPIOs** across the top **Hat2-Bus** (`2.54mm`) and bottom **Grove** (`2.0mm`)—avoiding ESP32-S3 strapping pins (`GPIO 0`, `GPIO 3`) and `UART0` (`GPIO 43/44`). Set `-DQWATCH_ENABLE_HAT_ROCKER=1` in `platformio.ini` once the external 3-way rocker is wired.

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

## 🛠️ Build & Flash (PlatformIO)

```bash
pio run -e m5stack-sticks3 -t upload
pio run -e m5stack-sticks3 -t uploadfs
pio device monitor -b 115200
```

---

## 🤝 Related Project

- **Q-Watch v1 (ESP32-S3 SuperMini + SH1106 OLED + Q-Link Android App):** [Vivek-live-now/Q-Watch](https://github.com/Vivek-live-now/Q-Watch)
