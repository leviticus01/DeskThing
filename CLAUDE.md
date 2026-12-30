# DeskThing

Arduino/PlatformIO firmware for a Seeed XIAO ESP32-C3 desk gadget: 128x64 SSD1306
OLED (I2C, 0x3C, rotated 180 degrees) and one active-high button on GPIO20 with an
external bias resistor. It cycles through weather, animations and a clock.
See README.md for user setup and the hardware test checklist.

## Commands

- Build: `pio run`. If `pio` is not on PATH: `%USERPROFILE%\.platformio\penv\Scripts\pio.exe run`
- Flash and monitor: `pio run -t upload`, then `pio device monitor` (115200 baud)
- Wireless upload: open Update in the device menu, set `DESKTHING_PASSWORD`, then
  `pio run -e ota -t upload`. Plain `pio run` builds only the USB environment.
- Native tests: `test\run_native.cmd` from an x64 VS Developer Command Prompt, or run
  `vcvars64.bat` first. Needs one earlier `pio run` to fetch Arduino_JSON.
  `pio test` is not used. Tests use a fake display, so check layout on hardware.
- CI: `.github/workflows/build.yml` builds and runs the native tests with g++ on Linux,
  so tests must compile with both MSVC and g++.

## Architecture

This is a single translation unit. `src/DeskThing.cpp` includes `src/header.h`, which
defines the globals and then includes the screen classes, so include order matters:
screen headers use `display`, `os_state` and the images declared before them. Do not
include `header.h` from a second .cpp file, because it defines non-inline globals.

- `DeskThing.cpp`: `setup()`, `loop()`, button handlers, setup web server, saved config
- `header.h`: libraries, pins, `OS_STATE_*`, global objects
- `device_config.h`: saved settings struct, validation, migration (shared with tests)
- `os_weather.h`: weather screen, background fetch task
- `weather_data.h`: validates One Call 3.0 JSON (shared with native tests)
- `runtime_helpers.h`: setup body assembler, password check, clock text (shared with tests)
- `os_clock.h`, `os_anim.h`, `os_settings.h`: the other active screens
- `os_update.h`: wireless update screen (ArduinoOTA)
- `html_settings.h`: setup page served at `/`; posts JSON to `/upload`
- `anims.h`: 1.6 MB of bitmap frames. Do not read it whole.
- `src/OLD/`: retired code; gitignored, local only, not compiled

### Screen flow

`os_state` selects the active screen. Boot goes CONNECTING -> WEATHER, or SETUP if
there are no credentials or WiFi fails for 30 s. The rotation in `loop()` is:
today (10 s) -> random animation -> clock (10 s) -> tomorrow (5 s) -> clock ->
day after (5 s) -> clock -> today.

A long press opens Settings, or selects the highlighted item there. A short press moves
the Settings selection, or leaves SETUP once WiFi is connected. It does nothing elsewhere.
Settings returns to weather after 30 s idle. SETUP opened by a failed connection closes
itself when WiFi returns and no client is joined; user-opened SETUP
(`setupRequested`) waits for a click.

### Rules to preserve

- Never block `loop()`. Screens use `millis()` with unsigned subtraction and a `tick()`.
- Only the loop task touches the display and writes NVS. The web server callback and the
  weather task hand results to it through FreeRTOS queues.
- Hold `jsonMutex` when parsing JSON: cJSON keeps global error state.
- A failed fetch must not replace the last good forecast; mark it stale instead.
- A failed connection must not erase saved credentials. Only Reset WiFi clears them,
  and it keeps all other settings.
- HTTPS requests wait for SNTP time, because certificate dates need a valid clock.
- `DeviceConfig` is stored as a raw struct in NVS (`credentials`/`config`). Changing its
  layout needs a new `version` and a migration in `decodeConfig()`, or settings are lost.
- OTA listens only while the Update screen is open. Failed passwords must not extend it.
- New OTA firmware is unconfirmed until `confirmFirmware()` runs; a restart before that
  rolls back. Do not call it before the firmware has shown that it works.
- Never log or commit API keys, WiFi credentials, or URLs containing them.
- The repo is public. Keep locations, company branding and personal details out of it;
  anything specific to one device belongs in the setup page.

## Platform notes

- Versions are pinned in `platformio.ini`: Arduino core 2.0.17 (ESP-IDF 4.4). Core 3.x examples may not compile.
- `header.h` declares `esp_crt_bundle_attach` by hand to avoid an Arduino header with
  the same name. Recheck that if the platform version changes.
- `ota_app.csv` has two 1.9 MB app slots. Partition changes only apply over USB, and
  moving `nvs` would erase saved settings.
