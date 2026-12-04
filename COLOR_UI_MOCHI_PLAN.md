# Q-Watch v2 — Colorful GUI, Cute Watchfaces, `.qapp` Color & Mochi Redesign Plan

> **Goal:** Transform `Q-Watch v2` from a stretched 1-bit monochrome OLED look into a non-monotonous, vibrant, icon-driven `240×135` Color IPS OS—rebuilding **Watchfaces & Main GUI/Launcher first**, then upgrading **each app one by one** (Weather, Compass, Health, Battery, Sound, Recon), then **Colorizing `.anim` & Redesigning MochiPet**, and adding **RGB565 Color Graphics ABI support for `.qapp` apps**—without breaking v1 `.qapp` binaries or `Q-Link` mirroring.

---

## 1. Current Diagnosis (Why It Feels Monochrome & Mochi Feels Broken)

### A. Display Pipeline Bottleneck (`src/display.cpp`)
- `s_ips_canvas` (`M5Canvas`) is already a native **`240×135` 16-bit RGB565** buffer with `direct_color_active` bypass hooks (`blitRgb565Frame`, `blitRgb332Frame`, `compositeOledOverlayOntoIps`).
- However, almost every screen (`drawAppHome`, `drawStandardMenu`, `drawAppWeather`, `drawAppCompass`, `drawAppHealth`, `drawAppBattery`, `drawAppWireless`, `drawAppMochi`) still draws into the `128×64` 1-bit `U8G2_M5STICK_VIRTUAL` buffer (`1024 B`) and stretches it `~1.875×2×` in a single palette color (`CYAN`, `GREEN`, `AMBER`, or `WHITE`).
- Result: Monotonous single-color screens, no gradients, no multi-color icons, no anti-aliased rings/cards, and coarse horizontal pixel scaling (`128 → 240`).

### B. Why `MochiPet` Currently Feels "Not Good" (`src/mochi_pet.cpp`, `src/ui_core.cpp`, `data/mochi/*.anim`)
1. **Static `.anim` loop locks out interactivity (`src/mochi_pet.cpp`):**
   - `MochiPet::begin()` calls `playAnim("happy", true)` (infinite loop), setting `is_playing_anim = true`.
   - `MochiPet::render()` returns immediately when `is_playing_anim` is true (`animEngine.drawFrame(0, 0); return;`), bypassing helmets, live `BMI270` IMU gaze tracking, blinking, snack feeding visuals, and even `STATS_HUD` / `EMOTE_PICKER` / `HELMET_PICKER` / `ANIM_PICKER`.
2. **Broken `CANCEL` / HUD flow (`src/ui_core.cpp`):**
   - While `is_playing_anim` is `true`, short `BtnB` (`CANCEL`) calls `toggleHud()` behind the scenes while `render()` keeps drawing the looping `.anim` frame.
3. **28 Monochrome `QANM` v1 `.anim` files (`data/mochi/*.anim`):**
   - All 28 Mochi `.anim` files (`~584 KB`) + 5 tactical `.anim` files are `128×64` 1-bit `QANM` v1, with several raw glitches (`intro.anim` inverted `76%–99%` white fill, `hello.anim` slow `360 ms` delay with `0%` blank frames, `gundam.anim` & `relaxed.anim` blank/flash frames).

---

## 2. Storage & Architecture Budget (Verified on `Q-Watch-v2`)

- **LittleFS Partition (`partitions_8MB.csv`):** `0x3E0000` (`~3.88 MB`).
- **Current `data/` usage:** `897 KB` total (`~3.0 MB` free!).
- **Hardware-accelerated `M5Canvas` (`s_ips_canvas`):** Already compiled in via `M5Unified` (`M5GFX`). Zero LVGL bloat, zero conflict with `.qapp` ELF apps or `Q-Link` `/api/v1/display/frame` (`1024 B`) mirroring.
- **Design Rule — Zero Monotony:** Every app gets its own distinct visual layout, accent color language, custom illustrations/icons, cards, arcs, or waveforms instead of repeating the same plain text box everywhere.

---

## 3. Phase 1 — UI Theme Engine & Display Foundation (`include/ui_theme.h`, `src/display.cpp`)

- Replace single-color `IPS_PALETTE_OPTIONS` (`CYAN`, `GREEN`, `AMBER`, `WHITE`) with rich multi-color **UI Themes** selectable in Display Settings (plus a `CLASSIC OLED` option for pure v1 nostalgia):
  - **Kawaii Pastel:** Deep berry/navy background, sakura pink, mint green, butter gold, sky blue.
  - **Cyber Cute:** Midnight `#070B14`, neon cyan, hot coral, electric violet, amber gold.
  - **Cozy Bento:** Warm charcoal, soft peach, sage green, cream white, soft indigo.
  - **Tactical 007:** Obsidian black, emerald green, radar lime, tungsten amber, crimson alert.
- Add reusable native `240×135` `M5Canvas` UI drawing helpers in `DisplayManager`:
  - `beginIpsDirectFrame()` / `endIpsDirectFrame()` (integrating cleanly with `direct_color_active`, toast overlays, and bottom status strip).
  - Rounded bento cards (`fillSmoothRoundRect` + subtle border), pill badges, `[ON]`/`[OFF]` toggle switches, smooth arc gauges (`drawArc`/`fillArc`), and crisp anti-aliased fonts (`fonts::Font2`, `fonts::Font4`, `fonts::FreeSansBold...`).

---

## 4. Phase 2 — Cute & Varied Native `240×135` Watchfaces (`drawAppHome`)

Rebuild the watchfaces first so the watch feels alive and joyful every time the screen wakes:
- Upgrade the 4 existing faces (`DIGITAL`, `ANALOG`, `RETRO LCD`, `MISSION`) so each has a completely distinct visual personality:
  1. **DIGITAL:** Crisp modern rounded time card, glowing seconds progress ring/bar, colored date pill, golden/blue weather pill, and green/coral battery badge.
  2. **ANALOG:** Anti-aliased color dial with luminous hour/minute ticks, smooth sweeping red/coral second hand, and circular date/battery sub-dials.
  3. **RETRO LCD:** Warm amber/mint retro Casio-style segment look with soft backlight glow, crisp pixel badges, and dual-row status strip.
  4. **MISSION:** 007 tactical glass HUD with emerald/cyan telemetry corners, mini attitude/battery bar, and crisp monospace readouts.
- Add **2 new cute color watchfaces** (`WATCH_FACE_COUNT: 4 → 6`):
  5. **MOCHI BUDDY:** Mini animated color Mochi on the left reacting to time of day, battery level, and `BMI270` tilt + rounded pastel clock digits and weather/steps pills on the right.
  6. **KAWAII PILL:** Soft bento-card layout (Time card, colored sun/cloud Weather icon card, radial Battery arc card, Steps/HR pill).

---

## 5. Phase 3 — Animated 18-App Icon Carousel Launcher & Styled Menus (`MAIN_MENU`, `drawStandardMenu`)

- **3-Card Horizontal Icon Carousel (`MAIN_MENU`):**
  - Replace the 4-row monochrome text list with a smooth `240×135` icon carousel for all **18 apps** (`CLOCK`, `WEATHER`, `COMPASS`, `HEALTH`, `IMU6500`, `IR REMOTE`, `SOUND`, `BME280`, `BATTERY`, `LED RGB`, `FILE MANAGER`, `APPS`, `ANIMATIONS`, `MOCHI PET`, `WIRELESS`, `VIBRATION`, `SETTINGS`, `ABOUT`).
  - Each app has a unique **multi-color pixel/vector icon** and category accent color inside a rounded glowing center card (`88×88`), with left/right neighbor cards peeking cleanly and smooth horizontal slide easing on `BtnB`/`BtnA` (`UP`/`DN`), plus bottom page dots.
- **Color Menus, Settings, File Manager & Top Bar:**
  - Upgrade `drawStandardMenu` / Settings screens to rounded pill selection bars, colored category header bar, colored `[ON]`/`[OFF]` pill switches, smooth scrollbar thumb, and file-type icons (`.qapp`, `.anim`, `.ir`, `/sd`) in `FileManager`.

---

## 6. Phase 4 — App-by-App Color GUI Overhaul (One by One)

Each subsystem gets its own bespoke `240×135` color interface rather than plain lists:
1. **Weather & BME280 (`drawAppWeather`, `drawAppBme`):** Sky/mood gradient card, multi-color weather art (golden sun rays, blue raindrops, violet storm bolt, starry moon), color-coded temperature/humidity/pressure sparkline graphs & mini gauges.
2. **Compass & Motion/3D (`drawAppCompass`, `drawAppMotion`, `drawAppWireframe3D`):** Glowing rotating compass rose (`N` crimson, `E/S/W` cyan/gold), bullseye bubble-level with green center-lock glow, and depth-shaded 3D wireframe cube & horizon.
3. **Health & Battery (`drawAppHealth`, `drawAppBattery`):** Live red/coral PPG pulse trace with pulsing heart icon + SpO2 arc; Battery Cockpit with radial SoC arc, green charging glow, and color-coded profile cards (`ECO`, `BALANCED`, `PERFORMANCE`).
4. **Sound / PolySynth & Beat Maker (`drawAppAudio`, `drawPolySynth`, `drawBeatMaker`, `drawJukebox`):** Color-coded synth channel bars, glowing neon beat-grid pads, multi-color live oscilloscope waveform, and musical badges.
5. **Wireless Recon & IR Remote (`drawAppWireless`, `drawAppIR`):** Color-banded Wi-Fi channel spectrum bars, pulsing green/amber BLE radar rings with colored RSSI blips, and colored pill-button IR Remote UI with TX flash indicator.

---

## 7. Phase 5 — `.anim` Colorizer & Interactive Color MochiPet Redesign

### 5.1 `.anim` Colorization & Cleanup (`tools/mochi_colorizer.py` + `tools/anim_packer.py`)
- Convert all **28 `data/mochi/*.anim`** + **5 `data/anim/*.anim`** from 1-bit `128×64` `QANM` v1 to **16-color `QANC` v2 `INDEXED4` (`120×68` / `240×135`)** (`~1.2–2.2 MB`, well within `3.88 MB` LittleFS):
  - Auto-fix inverted frames (`intro.anim`, `relaxed.anim`), trim `0%` blank frames (`hello.anim`, `gundam.anim`), tune frame delays (`hello.anim` `360 ms → 110 ms`), and add smooth visor rim + inner glow shading.
  - Semantic per-mood 16-color palettes (warm coral/cyan cute, rose/crimson love, multi-color `sushi`, cyber cyan/gold `gundam`, sky-blue `crying` tears, golden `dizzy` stars, midnight pastel `sleepy`).

### 5.2 Interactive Color MochiPet (`include/mochi_pet.h`, `src/mochi_pet.cpp`, `src/ui_core.cpp`)
- **Fix Render & Input Lock:** Stop looping `.anim` from hiding `render()` / `STATS_HUD` / pickers / helmets. Play `.anim` as reactive mood bursts that return cleanly to the live interactive face.
- **Native `240×135` `MochiPet::renderIps()`:**
  - Mood-reactive ambient backdrop + floating particles (hearts, notes, sparkles, Zzz, speed lines).
  - Colorized helmets (`CLASSIC`, `GUNDAM`, `CYBER`, `NEKO`, `TACTICAL`) + glossy tilt-tracking eyes + rosy blush + animated sushi/snack feed & heart bursts.
  - Discoverable bottom **Action Dock** (`[PET] [FEED] [PLAY] [HELMET] [EMOTES] [STATS]`), mini-play interaction, and persisted Friendship Level unlocks (Lv. 1–10).

---

## 8. Phase 6 — Color Graphics Support for `.qapp` Apps (`include/qwatch_api.h`, `src/qapp_loader.cpp`, `apps/*`)

### 6.1 Backward-Compatible `QWatchAPI` v2 Extension (`include/qwatch_api.h`)
- Bump `QAPP_API_VERSION` to `2U` while keeping `QAPP_MIN_COMPAT_VERSION 1U`, and add `QAPP_CAP_COLOR_GFX (1U << 10)` (`QAPP_CAP_ALL = 0x000007FFU`).
- **Append-only** RGB565 callbacks at the *end* of `struct QWatchAPI` (zero breakage for existing v1 `.qapp` binaries):
  - `is_color_display`, `get_screen_size` (`240×135` vs `128×64`), `color_clear`, `color_pixel`, `color_line`, `color_rect`, `color_round_rect`, `color_circle`, `color_triangle`, `color_text`, `color_bitmap_rgb565`, `color_flush`.
- Wire live callbacks in `src/qapp_loader.cpp` to `s_ips_canvas` and update `tests/mock_qwatch_api.*` & `tests/test_qapp_system.cpp`.

### 6.2 Upgrade Built-in `.qapp` Games & Tools One by One (`apps/*`)
Each app detects `api->api_version >= 2 && api->is_color_display && api->is_color_display()` for `240×135` color while preserving its `128×64` 1-bit fallback:
- `snake`, `pacman`, `breakout`, `space_impact`, `invaders`, `f1_race`, `tilt_ball`, `bounce`, `dice`, and `compass_hud`.

---

## 9. Slow, Step-by-Step Execution Order

1. **Step 1 — UI Theme Engine & Display Foundation:** `include/ui_theme.h` + Display Settings theme selector + `M5Canvas` rounded card/pill/gauge primitives.
2. **Step 2 — Cute & Varied Color Watchfaces:** Upgrade `DIGITAL`, `ANALOG`, `RETRO LCD`, `MISSION`, and add `MOCHI BUDDY` & `KAWAII PILL`.
3. **Step 3 — 18-App Icon Carousel Launcher & Styled Menus:** Multi-color icon carousel for `MAIN_MENU` + pill menus, toggles, status bar & `FileManager`.
4. **Step 4 — App-by-App Color GUI Overhaul:** Upgrade **Weather & BME280** → **Compass & Motion/3D** → **Health & Battery** → **Sound & Beat Maker** → **Wireless Recon & IR** one by one.
5. **Step 5 — `.anim` Colorizer & Interactive Color MochiPet:** `tools/mochi_colorizer.py` + `MochiPet` interactivity/render fix & `renderIps()`.
6. **Step 6 — `.qapp` Color Graphics ABI (`QWatchAPI` v2) & Game Upgrades:** Extend `QWatchAPI` + upgrade all 10 `.qapp` games/tools one by one.
7. **Continuous Verification:** Run host unit tests after every step, verify GitHub Actions (`Q-Watch v2 CI`) build, and test on M5StickS3 hardware (`uploadfs` + firmware flash).
