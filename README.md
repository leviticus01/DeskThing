# DeskThing

[![Build](https://github.com/leviticus01/DeskThing/actions/workflows/build.yml/badge.svg)](https://github.com/leviticus01/DeskThing/actions/workflows/build.yml)

A small desk display that cycles through current weather, a two-day forecast,
animations and a clock. It runs on a Seeed XIAO ESP32-C3 with a 128x64 OLED and
one button.

## Hardware

- Seeed Studio XIAO ESP32-C3
- 128x64 SSD1306 OLED, I2C, address `0x3C`
- Momentary push button and a pull-down resistor (10k is typical)

| Part | XIAO pin |
| --- | --- |
| OLED SDA | D4 (GPIO6) |
| OLED SCL | D5 (GPIO7) |
| OLED VCC / GND | 3V3 / GND |
| Button, one side | 3V3 |
| Button, other side | D7 (GPIO20), with the resistor from D7 to GND |

The picture is rotated 180 degrees to suit the original enclosure. If yours is
upside down, change `display.setRotation(2)` to `0` in `src/DeskThing.cpp`.

## Build and flash

Install [PlatformIO](https://platformio.org/), connect the board by USB, and run
this from the project directory:

```
pio run -t upload
```

Library and platform versions are pinned in `platformio.ini`.

If `pio` is not recognized, use the PlatformIO terminal in VS Code (PlatformIO icon >
Quick Access > Miscellaneous > New Terminal). On Windows you can also run it by its
full path: `& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe"`.

## First-time setup

You need an [OpenWeather](https://openweathermap.org/api) API key with access to
One Call 3.0, and the latitude and longitude of your location.

1. Join the WiFi network shown on the OLED, `DeskThing_Setup`. The password is
   on the OLED too. It is random and different for every device.
2. Open the address shown on the OLED, normally `http://192.168.4.1`.
3. Enter your WiFi details, API key, coordinates, temperature units and time
   zone, then save. The device restarts and connects.

If your time zone is not listed, choose "Other" and enter a POSIX TZ string such
as `PKT-5`. The sign is reversed from the usual UTC offset.

Temperatures are in Fahrenheit unless you choose Celsius.

## Using the button

- **Hold** on a normal screen to open the menu. **Click** to move, **hold** to
  select. The menu closes after 30 seconds without a press.
  - **Setup** opens the setup network to change any setting. Blank fields keep
    their saved values.
  - **Update** accepts new firmware over WiFi. See below.
  - **Reset WiFi** forgets the WiFi network only, then opens setup.
  - **Restart** and **Exit**.
- **Hold** while the device is connecting to open setup.
- **Click** on the setup screen to return to the normal screens, once online.

If WiFi is unavailable for 30 seconds, the device opens setup and keeps retrying
the saved network, at intervals of up to five minutes. It returns to the normal
screens by itself when WiFi comes back, unless someone is joined to the setup
network. Setup that you opened yourself stays open until you leave it.

## Wireless updates

The first install must be over USB. So must the upgrade from any version without
an **Update** menu item, because the flash layout changed. Saved settings are kept.

After that:

1. Choose **Update** in the menu. The OLED shows the device's IP address and
   password. The screen stays open for five minutes; click to cancel.
2. On a computer on the same network, run this from the project directory, with
   your own password:

   ```
   # Windows PowerShell
   $env:DESKTHING_PASSWORD = "abcd2345"
   pio run -e ota -t upload

   # Linux or macOS
   DESKTHING_PASSWORD=abcd2345 pio run -e ota -t upload
   ```

If `deskthing.local` is not found, or you have several devices, add
`--upload-port` and the IP address from the OLED. If the device accepts the
password but then never connects, allow Python through your computer's firewall:
the device connects back to the computer to fetch the firmware.

An interrupted update leaves the current firmware untouched. New firmware is kept
once it has stayed on WiFi for 10 seconds, or you use its menu to restart, save
settings or open Update. If it restarts before that, the device goes back to the
previous version.

## Security

Settings, including the WiFi password and API key, are stored unencrypted in the
device's flash. Anyone with physical access can read them, so use Reset WiFi and
erase the flash (`pio run -t erase`) before giving a device away. The setup page
uses plain HTTP and is only served while the setup screen is showing. During that
time, devices on your own network can also reach it if WiFi is connected.

Firmware is only accepted while the Update screen is open, and needs the device
password, which is the same one used for the setup network. Firmware is not signed
or encrypted in transit, and the password check is an old MD5 scheme, so only
update on a network you trust.

## Upgrading from an older version

WiFi credentials and the API key are kept, and the time zone stays US Eastern.
The location is no longer built in, so the weather screen shows "Set location in
setup" until you enter it from the menu's Setup item.

## Tests

On Windows with the Visual Studio C++ build tools, run `pio run` once to install
the libraries, then run `test\run_native.cmd` from an x64 Developer Command
Prompt. GitHub Actions builds the firmware and runs the same tests on every push
and pull request. The tests use a fake display. Check these on a real device:

- Setup saves, the browser shows the response, and the device restarts. Invalid
  input shows an error and changes nothing.
- Boot with the router off, then turn it on. The device returns to the normal
  screens without a click.
- Open Setup from the menu while online. It stays open until clicked.
- The menu closes after 30 seconds, and its text and arrow fit the screen.
- Weather loads. With WiFi lost, the last forecast stays and is marked stale.
- A wireless update shows progress and restarts into the new version. A wrong
  password is refused, and an interrupted update leaves the old version working.
- The clock and forecast day names are right for the chosen time zone.

## License

The code is released under the [MIT License](LICENSE). It does not cover the
animation artwork in `src/anims.h` or the GNU FreeFont fonts in
`src/FreeMono*.h`, which remain under their owners' terms.
