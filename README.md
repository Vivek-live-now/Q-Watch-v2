# 007 Q-Watch v2.0 ⌚🕶️

> **Next-Generation Modular Tactical Smartwatch & Cyber-Deck**  
> Successor to [**Q-Watch v1**](https://github.com/Vivek-live-now/Q-Watch) — engineered for the **M5Stack M5StickS3** (**ESP32-S3-PICO-1-N8R8**, 8MB Flash, 8MB PSRAM, 1.14" 135×240 Color IPS, ES8311 I2S Audio + 1W Speaker, MEMS Mic, BMI270 IMU, RX8130 RTC, and IR Transceiver) with modular Grove / Hat2-Bus expansion.

> [!NOTE]
> **Status: Initial v2.0 Repository Scaffold**  
> This repository is currently initialized with the baseline PlatformIO + `M5Unified` bring-up scaffold. Porting the full Q-Watch v1 subsystem suite and building the modular expansion hat is planned next.

---

## 🚀 v1 → v2 Hardware Leap

| Subsystem | Q-Watch v1 (Perfboard Build) | Q-Watch v2 (M5StickS3) |
| :--- | :--- | :--- |
| **MCU** | ESP32-S3 SuperMini (4MB Flash / 2MB PSRAM) | **ESP32-S3-PICO-1-N8R8 (8MB Flash / 8MB PSRAM)** |
| **Display** | 1.3" 128×64 Monochrome OLED (SH1106) | **1.14" 135×240 Color IPS TFT (ST7789P3)** |
| **Audio** | Piezo Buzzer (PWM) | **ES8311 24-bit I2S Codec + AW8737 1W Cavity Speaker + MEMS Mic** |
| **IMU & RTC** | MPU-6500 (external) + Software/NTP RTC | **Onboard BMI270 6-Axis IMU + Hardware RX8130 RTC** |
| **Infrared** | External 38kHz IR LED + Receiver | **Onboard IR Transmitter & Receiver** |
| **Expansion** | Point-to-point magnet wire perfboard | **Plug-in Grove (HY2.0-4P) + Top Hat2-Bus (16P) Tactical Hat** |

---

## 🧭 v2.0 Roadmap & Planned Architecture

- **Core Ports from [Q-Watch v1](https://github.com/Vivek-live-now/Q-Watch):**
  - Color-upgraded Watch Faces (Digital, Analog, Retro Casio, Tactical 007 HUD)
  - Color **Dasai Mochi** Procedural Emote Pet + 6-Axis IMU Physics
  - **Micro-ELF `.qapp` Dynamic App Loader** (with 8MB PSRAM headroom)
  - **Flipper Zero / Bruce `.ir` Transceiver** (noting speaker amp mute during active IR RX)
  - **TinyML Gesture AI**, **Wi-Fi/BLE Recon Suite**, and **Q-Link Android Companion** compatibility
- **New v2.0 Capabilities:**
  - **I2S Polyphonic Synth & Voice Lab:** True 1W speaker output + MEMS microphone audio visualizer / voice notes
  - **Modular Tactical Hat (Grove / Hat2-Bus):** Detachable expansion board carrying **BME280**, **QMC5883P Magnetometer**, **MAX30102 Pulse Oximeter**, and **MicroSD Card Storage** for large `.ir` databases, color animations, and audio packs

---

## 📂 Current Repository Structure

```text
Q-Watch-v2/
├── include/
│   └── hw_config.h       # M5StickS3 hardware constants & planned expansion addresses
├── src/
│   └── main.cpp          # Minimal M5Unified bring-up display entrypoint
├── platformio.ini        # PlatformIO ESP32-S3 (8MB Flash / PSRAM) configuration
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
