# Q-Watch v2 Migration & Architecture Plan

> **Purpose of this document:** Session handoff & step-by-step migration tracker for porting the full strategic [**Q-Watch v1**](https://github.com/Vivek-live-now/Q-Watch) embedded OS onto the **M5Stack M5StickS3 (K150)** without losing any of v1's original mechanisms or optimizations.

---

## 1. Core Working Agreement & Rules

1. **Preserve original Q-Watch architecture & optimizations:** Never replace v1 subsystems (`qapp_loader`, `Q-Link`, `PowerManager`, `IREngine`, `PolySynth`, `MochiPet`, `AnimEngine`, `GestureAi`, `AirMouse`, `WirelessRecon`, `FileManager`, `SensorManager`) with simplified rewrites. Adapt **only the Hardware Abstraction Layer (HAL)** for M5StickS3.
2. **Study → Discuss → Implement workflow:** For each remaining layer:
   - Read and study all v1/v2 source files in that layer first.
   - Surface subtle catches, hardware quirks, and concrete M5StickS3 upgrade opportunities.
   - Discuss and agree on changes with the user before editing code.
   - Verify with local host tests (`tests/`) and GitHub Actions (`Q-Watch v2 CI`).
3. **Zero-soldering priority first:** Everything onboard M5StickS3 (`ST7789P3` IPS, `BtnA`/`BtnB`, `BMI270` IMU, `RX8130` RTC, `M5PM1` PMIC, `ES8311` 1W speaker, MEMS mic, IR TX/RX `46`/`42`, Wi-Fi/BLE) must work before requiring any external Hat soldering.

---

## 2. Target Hardware & Pinout Reference (`M5StickS3`)

- **SoC / Memory:** `ESP32-S3-PICO-1-N8R8` (`8 MB` Quad Flash, `8 MB` OPI PSRAM, Dual-Core Xtensa LX7 @ 240 MHz)
- **Onboard Peripherals (managed via `M5Unified` `^0.2.17`):**
  - **Display:** `1.14"` `135×240` Color IPS (`ST7789P3`), driven at rotation `1` (`240×135`) via virtual `U8G2_M5STICK_VIRTUAL` (`128×64` `1024B` buffer → direct `M5Canvas` 2×/scaled blit + 7 px bezel)
  - **Buttons:** `M5.BtnA` (GPIO 11, front) & `M5.BtnB` (GPIO 12, side). ⚠️ **`BtnPWR` is reserved by `M5PM1` PMIC** (single-click reset, double-click power off, long-press download mode) — do not bind UI actions to `BtnPWR`.
  - **Audio:** `ES8311` 24-bit I2S codec + `AW8737` amp + `1W` speaker + MEMS mic. ⚠️ **`M5.Mic` and `M5.Speaker` share `I2S_NUM_0`** (mutually exclusive: must call `.end()` on one before `.begin()` on the other).
  - **IR:** Onboard `IR_TX = GPIO 46`, `IR_RX = GPIO 42`. ⚠️ Disable speaker amp (`M5.Speaker.end()`) while `IREngine::startCapture()` is active.
  - **IMU / RTC / PMIC:** `BMI270` 6-axis IMU (`M5.Imu`), `RX8130` hardware RTC (`M5.Rtc`), `M5PM1` PMIC (`M5.Power`, `250 mAh` LiPo).

### Locked External Expansion Pinout (`include/hw_config.h`)
All-digital layout avoiding strapping pins (`GPIO 0`, `GPIO 3`) and `UART0` (`GPIO 43/44`):

| Subsystem | Pins | Location / Notes |
| :--- | :--- | :--- |
| **MicroSD (SPI)** | `SCK=5`, `CS=4`, `MISO=6`, `MOSI=7` | Top `Hat2-Bus` (`2.54 mm`, right pins 2/4/6/8) |
| **3-Way Rocker** | `UP=1`, `OK=8`, `DOWN=2` | Top `Hat2-Bus` (`INPUT_PULLUP`, enable via `-DQWATCH_ENABLE_HAT_ROCKER=1`) |
| **External I2C** | `SDA=9`, `SCL=10` | Bottom `Grove` (`2.0 mm`, cut 4-pin 2mm female header fits). ⚠️ Grove Pin 2 is `EXT_5V` (not 3.3V); feed raw 3.3V sensors from Hat2 `3V3_L2` (Pin 13L). |

---

## 3. Build & Verification Environment Notes

- **Termux (`aarch64`):** Local `pio run` for `esp32s3` cannot run natively because PlatformIO does not publish `toolchain-xtensa-esp32s3` for Android `aarch64`.
- **ESP32-S3 Firmware Build:** Verified via GitHub Actions workflow [`.github/workflows/platformio.yml`](.github/workflows/platformio.yml) (`pio run -e m5stack-sticks3`), which also uploads `firmware.bin`, `bootloader.bin`, and `partitions.bin` (`qwatch-v2-m5sticks3`).
- **Local Host Tests:** Run `python3` / `g++ -DHOST_TEST` suites under [`tests/`](tests/) (do not use `/tmp` on Termux; compile test binaries inside `tests/` or `$TMPDIR` and delete after running).
- **Important ESP32 HAL Gotchas:**
  - `esp32-hal-gpio.h` defines `#define ANALOG 0xC0` — always prefix enum members (e.g. `FACE_ANALOG`).
  - ESP32-S3 PIE has **no** unsigned saturating add (`ee.vadds.u8` does not exist; only signed `ee.vadds.s8/s16/s32`).
  - Arduino defines `min`/`max` macros — use `std::min` / `std::max` (`<algorithm>`) for template calls.

---

## 4. Layer-by-Layer Migration Checklist

### Baseline Status
- `6e85751`: Full authentic Q-Watch v1 codebase (`include/`, `src/`, `apps/`, `data/`, `tools/`, `tests/`) ported onto initial M5StickS3 HAL.

---

### [x] Layer 1 — Flash Layout, Boot Guard, SIMD, GDMA & Display Pipeline (**COMPLETED**)
- **Commits:** `6e85751`, `c52e184`
- **Verified:**
  - Host tests: `tests/test_simd_audit.py` (7/7), `tests/test_gdma_system_host.cpp` (4/4), `tests/test_wireframe_3d_host.cpp` — all passed.
  - CI Run `46924326490` (`2m47s`): `RAM: 30.5% (99,880 / 327,680 B)`, `Flash: 57.9% (2,427,049 / 4,194,304 B)`.
- **Completed Changes:**
  - [`partitions_8MB.csv`](partitions_8MB.csv) + [`platformio.ini`](platformio.ini): Custom `4 MB` `app0` + `~3.88 MB` (`0x3E0000`) LittleFS layout (`qio_opi` PSRAM).
  - [`src/display.cpp`](src/display.cpp) + [`include/display.h`](include/display.h): `U8G2_M5STICK_VIRTUAL` preserving the `1024B` `oled.getBufferPtr()` contract + direct raw `uint16_t*` blit to `240×135` `ST7789P3` (`M5Canvas`) + 7 px bezel with virtual RGB LED dot (`ledManager.getActiveColor()`) and battery micro-gauge.
  - [`include/settings_data.h`](include/settings_data.h), [`src/settings_data.cpp`](src/settings_data.cpp), [`include/ui_core.h`](include/ui_core.h), [`src/ui_core.cpp`](src/ui_core.cpp): Added `IPS COLOR` selector (`CYAN`, `GREEN`, `AMBER`, `WHITE`).
  - [`src/simd_accel.cpp`](src/simd_accel.cpp): Corrected upper-angle `s_sin_lut_q14` values (`0°..90°`).
  - [`src/main.cpp`](src/main.cpp): Added `M5.Power.setExtOutput(false)` in `s_safe_mode_active` brownout/boot-loop guard.

---

### [x] Layer 2 — Inputs, Power Governor & Hardware RTC (**COMPLETED**)
- **Commit:** `6dfdf98`
- **Verified:**
  - Host tests: `tests/test_layer2_host.cpp` (ButtonManager Option A + PowerManager 250 mAh model) and Layer 2 checks in `tests/test_suite.py` (tests 4, 14–24, 28, 32, 33, 36, 37, 49) — all passed.
  - CI Run `46932857891` (`3m47s`): `RAM: 30.5% (99,912 / 327,680 B)`, `Flash: 57.9% (2,429,285 / 4,194,304 B)`.
- **Completed Changes:**
  - [`include/button_manager.h`](include/button_manager.h) & [`src/button_manager.cpp`](src/button_manager.cpp): Implemented Option A zero-solder 2-button routing (`<450ms` instant `UP`/`DN`, `450..1099ms` `OK`/`CANCEL` short on release, `>=1100ms` immediate `LONG_PRESS` with speaker threshold ticks and no double-fire, tap-and-hold `UP`/`DN` `LONG_PRESS` + `REPEAT`, cold-wake `absorbHeldButtons()`), plus fixed `QWATCH_ENABLE_HAT_ROCKER=1` hardware debounce isolation (`updateHardwareButtons()`).
  - [`src/ui_core.cpp`](src/ui_core.cpp): Consumed `btnManager.getComboEvent()` (`COMBO_EVT_CANCEL_OK` quick exit in `APP_RUNNING` & `AirMouse` without leaking `hasAnyEvent()`), fixed `SleepEngine::DISPLAY_OFF` (`PERFORMANCE`) wake-loop bug in `enterDeepSleep()` & `loop()`, enabled both `M5_BTN_A_PIN` and `M5_BTN_B_PIN` sleep wakeups with RTC pullups + `M5.Power.setExtOutput(false)` in silent deep sleep wake.
  - [`include/power_manager.h`](include/power_manager.h), [`src/power_manager.cpp`](src/power_manager.cpp), [`src/display.cpp`](src/display.cpp): Updated `NOMINAL_BATTERY_MAH` to `250.0f` and IPS current model (`formatProfileRuntimeEstimate()` in Battery Cockpit), added `BtnA`+`BtnB` RTC pullups + `setExtOutput(false)` before `esp_deep_sleep_start()`, and suppressed pre-sleep clear flash in `DisplayManager::setPowerSave(true)`.
  - [`include/clock.h`](include/clock.h), [`src/clock.cpp`](src/clock.cpp), [`src/main.cpp`](src/main.cpp), [`src/wifi_portal.cpp`](src/wifi_portal.cpp), [`src/timekeeping.cpp`](src/timekeeping.cpp): Synced `timezone_idx` <-> `configManager.timezone` across boots and safe-mode, applied offline `setenv`/`tzset` refresh in `setTimezoneIdx()`, validated `RX8130` day/time bounds on boot, and guarded `AlarmManager::loop()` on `qclock.isTimeSet()`.
  - [`include/settings_data.h`](include/settings_data.h), [`src/anim_engine.cpp`](src/anim_engine.cpp), [`tests/test_suite.py`](tests/test_suite.py), [`tests/test_layer2_host.cpp`](tests/test_layer2_host.cpp): Guarded `<Arduino.h>` / host test compilation and added C++ Layer 2 host unit suite.

---

### [x] Layer 3 — Sensors, Filtering, TinyML Gesture AI & 3D Engine (**COMPLETED**)
- **Commit:** `0f7c8c9`
- **Verified:**
  - Host tests: `tests/test_layer3_host.cpp` (4/4), `tests/test_mag_filter_host.cpp` (4/4), `tests/test_wireframe_3d_host.cpp` (3/3), `tests/test_simd_audit.py` (7/7), and Layer 3 checks in `tests/test_suite.py` (tests 10, 11, 12, 40, 42, 49, 51, 52, 54, 55) — all passed.
  - CI Run `47023698497` (`2m41s`): `RAM: 30.5% (99,912 / 327,680 B)`, `Flash: 57.9% (2,429,541 / 4,194,304 B)`.
- **Completed Changes:**
  - [`platformio.ini`](platformio.ini) & [`src/main.cpp`](src/main.cpp): Bumped `M5Unified` to `^0.2.22` (includes StickS3 `BMI270` axis orientation fix #342), set `fallback_board = board_M5StickS3`, and gated Grove `M5.Power.setExtOutput(true/false)` around initial sensor probing.
  - [`include/sensors.h`](include/sensors.h), [`src/sensors.cpp`](src/sensors.cpp), [`src/max30102_manager.cpp`](src/max30102_manager.cpp), [`src/ui_core.cpp`](src/ui_core.cpp): Added `M5.Imu.update()` + `int16_t` saturation clamping in `readMpu()`, configured `M5.Imu.setAxisOrder(axis_y_pos, axis_x_neg, axis_z_pos)` for Landscape `rotation(1)` (`+ax`=12h top, `+ay`=9h left, `+az`=out), fixed right-handed `filt_pitch -= gy * dt` & `zeroLevel()` sign alignment, preserved sub-LSB float gyro auto-zeroing, guarded `BME280` `NaN` reads, stopped 4s empty-bus mag polling unless a mag was found or manually probed, skipped `SparkFun` `Wire.begin()` reset when `0x57` NACKs, and added `HOST_TEST` harnesses.
  - [`include/gesture_ai.h`](include/gesture_ai.h) & [`src/gesture_ai.cpp`](src/gesture_ai.cpp): Fixed chronological ring-buffer feature traversal (eliminating wrap-boundary spike artifacts), added mean-centered `0.08g` hysteresis zero-crossings, tuned `s_gesture_weights`/`s_gesture_bias` so resting poses stay `IDLE` even in `SENS_ULTRA`, and fixed `ACTION_WAKE_SCREEN` to call `ui.wakeDisplay()` when dimmed/off.
  - [`include/wireframe_3d.h`](include/wireframe_3d.h), [`src/wireframe_3d.cpp`](src/wireframe_3d.cpp), [`src/air_mouse.cpp`](src/air_mouse.cpp): Throttled `Wireframe3D::update()` to `20 ms` (`~50 FPS` smooth `AUTO_SPIN`), aligned `AirMouse` landscape gyro axes (`roll=gx`, `pitch=gy`, `yaw=-gz`), and added [`tests/test_layer3_host.cpp`](tests/test_layer3_host.cpp).

---

### [x] Layer 4 — Audio (`PolySynth` + `SoundManager`), `MochiPet`, `AnimEngine` & Native IPS Color Animations
- **Commit:** `3d54724` (CI Run `47027848808`, `Q-Watch v2 CI`: `success` in `146.75s` — **RAM:** `31.1%` / `101976 B` of `327680 B`, **Flash:** `58.0%` / `2434793 B` of `4194304 B`)
- **Host Verification:** `tests/test_anim_system.cpp` (`[1/5]..[6/6]` including legacy 1-bit `QANM` v1 + native `QANC` v2 `RGB332` `120x68`/`240x135` & `INDEXED4` 4-bit palette), `tests/test_layer4_host.cpp` (5 checks: `PolySynth` I2S 128 DC midpoint, centered headroom `[96..159]`, 4-voice zero-wraparound `[7..250]`, 64-byte oscilloscope buffer, all 4 songs), `tests/test_poly_synth_host.cpp`, `tests/test_mochi_system.cpp`, `tests/test_simd_audit.py` (7 sections), `test_suite.test_animation_engine()`, `test_suite.test_mochi_pet_system()`, `test_suite.test_poly_synth_and_simd_mixing()`, and `tools/anim_packer.py` color round-trip (`tmp_rgb332.anim` + `tmp_idx4.anim`).
- **Completed Changes:**
  - [`include/sound_manager.h`](include/sound_manager.h), [`src/sound_manager.cpp`](src/sound_manager.cpp): Passed actual sequence note duration (and `UINT32_MAX` for continuous `setToneDuty`) into `M5.Speaker.tone()`, and applied `M5.Speaker.setVolume()` immediately on `setMasterSwitch()` / `setVolumePct()`.
  - [`include/poly_synth.h`](include/poly_synth.h), [`src/poly_synth.cpp`](src/poly_synth.cpp): Replaced monophonic buzzer `setToneDuty()` switching with 4-channel 8-bit unsigned `8000 Hz` I2S PCM playback (`M5.Speaker.playRaw()` via a `4x256` DMA ring buffer and `simd_mix_audio_8bit()` centered around `128`), keeping `last_mix_buf[64]` oscilloscope output and `!QWATCH_M5STICKS3` fallback intact.
  - [`src/mochi_pet.cpp`](src/mochi_pet.cpp): Converted blocking `delay()` + `playTone()` chains in `triggerSound()` to non-blocking `playSequence()` melodies.
  - [`include/display.h`](include/display.h), [`src/display.cpp`](src/display.cpp): Added `240x135` direct-color IPS bypass hooks (`blitRgb565Frame`, `blitRgb332Frame`, `drawColorBootFrame`) and `compositeOledOverlayOntoIps()` so HUD/toast banners render cleanly over native color frames.
  - [`include/anim_engine.h`](include/anim_engine.h), [`src/anim_engine.cpp`](src/anim_engine.cpp), [`tools/anim_packer.py`](tools/anim_packer.py): Added `QANC` v2 color `.anim` (`ANIM_FMT_RGB332` and `ANIM_FMT_INDEXED4` 16-color palette) with lazy PSRAM/heap buffers while preserving 100% legacy `QANM` v1 1-bit compatibility, upgraded `playDefaultBootAnimation()` on `QWATCH_M5STICKS3` to a `240x135` color Q-Branch boot sequence with working `BtnA`/`BtnB` skip (`M5.update(); btnManager.loop()`), and added `--color-mode` / `--color-res` to `tools/anim_packer.py`.

---

### [x] Layer 5 — `IREngine`, Micro-ELF `.qapp` Loader & `FileManager`
- **Commit:** `56888fe` (CI Run `47030172468`, `Q-Watch v2 CI`: `success` in `171.95s` — **RAM:** `31.2%` / `102216 B` of `327680 B`, **Flash:** `58.8%` / `2467449 B` of `4194304 B`)
- **Host Verification:** `tests/test_layer5_host.cpp` (`[1/4]..[4/4]`: `QAppLoader::resolveSandboxPath()` `/apps/` traversal & `%2e%2e` rejection, `validateFileHeader()` uint32 wraparound guard, deferred exit flag lifecycle, `FileManager` path safety & `/sd/` prefix isolation), `tests/test_qapp_system.cpp` (`ALL RELOCATABLE LOADER & POC TESTS PASSED`, all 10 built-in `.qapp`s & 100-cycle stress tests), plus `test_suite.test_qapp_abi_and_system()` & `test_suite.test_ir_overhaul_suite()`.
- **Completed Changes:**
  - [`include/ir_engine.h`](include/ir_engine.h), [`src/ir_engine.cpp`](src/ir_engine.cpp): Fixed `stopCapture()` to restore `M5.Speaker.begin()` + `soundManager.reinitHardware()` (preserving volume/master mute), wrapped `runLoopbackTest()` speaker handoff, guarded `sendParsed()` / `sendRaw()` against active IR RX capture, and added `apiHasReceived()` / `apiGetReceived()` RX caching.
  - [`include/qapp_loader.h`](include/qapp_loader.h), [`src/qapp_loader.cpp`](src/qapp_loader.cpp): Enforced strict `resolveSandboxPath()` (`/apps/` sandbox) on `live_file_*`, deferred `live_exit_app()` (`requestExit()` -> `unloadApp()` post-callback to eliminate UAF), stopped IR RX capture on `unloadApp()`, added uint64 header arithmetic & relocation bounds checks, wired `live_ir_has_received` / `live_ir_get_received`, and kept `supported_caps = QAPP_CAP_ALL`.
  - [`include/file_manager.h`](include/file_manager.h), [`src/file_manager.cpp`](src/file_manager.cpp), [`src/anim_engine.cpp`](src/anim_engine.cpp), [`src/ui_core.cpp`](src/ui_core.cpp), [`src/display.cpp`](src/display.cpp): Added opt-in Hat2 MicroSD mount (`mountSd()` / `unmountSd()` / `isSdMounted()` on dedicated `HSPI` `SCK=5, MISO=6, MOSI=7, CS=4` with zero auto-probe on boot), transparent `/sd/...` routing across `FileManager`, `AnimEngine::open()`, and `QAppLoader`, plus `[MOUNT SD]` / `[UNMOUNT SD]` toggle and SD stats in File Manager & Storage Info UI.

---

### [x] Layer 6 — `Q-Link` Android Companion, Wi-Fi Portal & `WirelessRecon`
- **Commit:** `a929f30` (CI Run `47031398616`, `Q-Watch v2 CI`: `success` in `142.39s` — **RAM:** `31.2%` / `102216 B` of `327680 B`, **Flash:** `58.8%` / `2467981 B` of `4194304 B`)
- **Host Verification:** `tests/test_layer6_host.cpp` (`[1/4]..[4/4]`: `QANM` v1 & `QANC` v2 `RGB332`/`INDEXED4` header validation + corrupt rejection, `WirelessRecon` scan/monitor lifecycle, `QLinkCompactTelemetry`), `tests/test_qlink.cpp` (`ALL Q-LINK PROTOCOL TESTS PASSED`), `tests/test_wireless_recon.cpp` (`ALL WIRELESS RECON TESTS PASSED`), `tests/test_layer5_host.cpp` (`ALL LAYER 5 HOST TESTS PASSED`), `test_suite.test_wireless_recon()`, `test_suite.test_qlink_protocol()`, `test_suite.test_wifi_ble_coexistence_and_boot_loop_guard()`, and firmware checks `1..4` of `test_suite.test_media_upload_integrity_and_export_suite()`.
- **Completed Changes:**
  - [`include/qlink.h`](include/qlink.h), [`src/qlink.cpp`](src/qlink.cpp), [`src/wifi_portal.cpp`](src/wifi_portal.cpp): Extended `validateAnimHeader()` (with streaming `header_only` support) to accept both legacy `QANM` v1 (`128x64`) and native IPS color `QANC` v2 (`RGB332` & `INDEXED4`) animations across BLE uploads, REST `/api/v1/fs/upload`, and Portal uploads; routed all BLE (`MKDIR`, `RENAME`, `COPY`, `DOWNLOAD`, upload), REST, and Web Portal file operations through `fileManager` so mounted `/sd/...` paths are wirelessly accessible.
  - [`src/wireless_recon.cpp`](src/wireless_recon.cpp): Applied `wifiPortal.configurePowerSave()` and `wifiPortal.applyTxPower()` on `WiFi.mode(WIFI_STA)` transitions and monitor/scan exits, and automatically resumed `QLink` BLE advertising (`qlink.resumeBleAdvertising()`) on `stopBleScan()` whenever `qlink.isBleEnabled()` is active.

---

### [ ] Post-SSC CGL Hardware Phase — Physical Hat & Exclusives
- Wire Top `Hat2-Bus` (`MicroSD` + `3-Way Rocker`, set `-DQWATCH_ENABLE_HAT_ROCKER=1`) and Bottom `Grove` (`BME280`, `QMC5883P`, `MAX30102` powered from `3V3_L2`).
- Flash LittleFS `data/` (`pio run -e m5stack-sticks3 -t uploadfs`) and hardware-test all 6 layers on M5StickS3.
- Optional M5StickS3 exclusives (only after v1 parity): `M5.Mic` spectrum/voice triggers (respecting `M5.Speaker.end()`/`begin()` exclusive I2S handoff) and optional native color mode extensions.
