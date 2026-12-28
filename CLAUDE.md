# CLAUDE.md

Public repo: no IPs, hostnames or credentials here. Local paths, the serial port and broker details are in the gitignored `CLAUDE.local.md`.

## Project Type

Arduino/ESP32 firmware project. The entire application is a single sketch (`KeroDisplay/kerodisplay/kerodisplay.ino`) flashed to an ESP32-2432S028R "CYD" (Cheap Yellow Display). There is no PlatformIO project file and none should be added; the sketch builds fine from the terminal with `arduino-cli` (see below), which reproduces the IDE build instead of recreating its config as PlatformIO flags.

## Building & Flashing

- **Board:** "ESP32 Dev Module" (`esp32:esp32:esp32`)
- **Partition Scheme:** "Huge App (3MB No OTA/1MB SPIFFS)" (`PartitionScheme=huge_app`). Mandatory: the sketch is about 1.74MB against the 1.2MB default app partition, so it will not fit otherwise. It currently sits at roughly 56% of the 3MB partition.
- From the Arduino IDE: open `KeroDisplay/kerodisplay/kerodisplay.ino` and Upload.

From a terminal, point `arduino-cli` at the Arduino IDE's own directories so it uses the same core and the same patched libraries rather than resolving its own:

```
arduino-cli --config-file <cfg> compile \
  --fqbn esp32:esp32:esp32:PartitionScheme=huge_app --build-path <build> <sketchdir>
arduino-cli --config-file <cfg> upload \
  -p COM5 --fqbn esp32:esp32:esp32:PartitionScheme=huge_app --input-dir <build> <sketchdir>
```

where the config sets `directories.data` to the `Arduino15` folder and `directories.user` to the sketchbook.

Library versions, as verified working on 2026-08-13:

- ArduinoJson 7.4.3
- HttpClient 2.2.0
- TFT_eSPI 2.5.43
- WifiManager 2.0.17
- XPT2046_Touchscreen 1.4
- lvgl 9.5.0
- PubSubClient 2.8

`lvgl` and `TFT_eSPI` do make breaking API changes between versions, so treat a version bump as something to verify rather than assume. The `lv_conf.h` in this repo was authored for lvgl 9.2.2 and still compiles and runs correctly on 9.5.0.

`tests/monitor.cpp` is a small host test for the pure helpers in `monitor.h` (dates, sensor age, buying titles, gauge size). Run it with `g++ -std=c++17 tests/monitor.cpp -o monitor && ./monitor`; no output means it passed. Everything else is verified by flashing to hardware and watching the serial console at 115200 baud. Flash a build of the **unmodified** sketch first when chasing odd runtime behaviour: compiling a baseline is not the same evidence as running one.

**Capturing a boot log from Windows** without the IDE: open the port with .NET `System.IO.Ports.SerialPort` at 115200, keep `DtrEnable` false (so IO0 stays high and it boots normally instead of entering flash mode), pulse `RtsEnable` true for ~200 ms then false (RTS drives EN, i.e. reset), then read `ReadExisting()` in a loop.

**Diagnosing "no data but WiFi is fine":** the boot log line `MQTT config: broker=, port=1883, user=` with no following "Setting up MQTT client..." means the `kerotank` Preferences keys are blank. Blank broker or user skips MQTT entirely (no attempt, no retry). Likely cause is a pass through the WiFiManager captive portal with those fields left empty, which saves empty strings. The weather keys in the same namespace surviving does not mean NVS was intact. Fix it without reflashing: POST to `/save` on the device IP (printed at boot as "Settings page:") with form fields `broker`, `port`, `user`, `pass`; blank `pass` keeps the stored one, and the device reboots itself.

## Library Config Override Pattern

The folders `lvgl/`, `TFT_eSPI/`, and `PubSubClient/` at the repo root are **not** vendored library copies — they hold patched header files (`lv_conf.h`, `User_Setup.h`, `PubSubClient.h`) that must be copied over the corresponding files inside the user's installed Arduino libraries (`~/Documents/Arduino/libraries/<libname>/...`). The CYD-specific TFT pin mapping and the LVGL build configuration both live there, so editing them in the installed library and not in this repo will leave the next clone broken.

If you change any of those headers, the change only takes effect on a device after the file is copied into the Arduino libraries folder and the sketch is rebuilt.

## Runtime Architecture

The sketch is event-driven around two loops/inputs that share global state:

1. **LVGL UI loop.** `lv_timer_handler()` in `loop()` redraws the screens. Five screens are pre-built once during `setup()` and updated in place by `update_oiltank_ui()`. Screens advance by tap (400 ms debounce) or by `auto_switch_timer`, whose period is reset on every advance to that screen's own hold time (`SCREEN1_HOLD_MS` is 60s, screens 2 to 5 are 30s each).

2. **MQTT callback.** `mqtt_callback()` is the single point of data ingress. It parses four topics:
   - `oiltank/level` populates the `OilTankData` struct (litres, %, temperature, PPL, cost, `bars_remaining`, etc.).
   - `oiltank/analysis` populates `OilTankAnalysis`.
   - `oiltank/cost_analysis` populates the cost figures shown on screen 3.
   - `oiltank/buying` populates the buying advice on screen 5.
   All call `update_oiltank_ui()` immediately on success. Field names in the JSON payload are the contract with the KeroTrack backend, so adding a new displayed field means coordinating a new key on both sides.

There is **no backlight scheduling**. It was removed in `ab19f29` (2026-05-08) along with wake-on-touch. The backlight is set once at boot from the `brightness` pref (default 255) and never touched again, and nothing in the firmware ever writes that pref. Do not reintroduce dimming as burn-in protection: the CYD is an ILI9341 TFT LCD, not an OLED, so it is not subject to permanent burn-in. The screen rotation is sufficient.

**MQTT reconnection.** A configured broker that is unreachable is handled entirely by `mqtt_try_reconnect()` in `loop()`, with backoff escalating 1s, 2s, 5s, 15s, 30s and capping at 60s. It resubscribes on success. No user action is needed after a broker outage. Note `MQTT_SOCKET_TIMEOUT` is 15 in the patched `PubSubClient.h`, so while the broker host is unreachable each attempt blocks `loop()` for up to 15s and the UI visibly freezes for that long. `setup()` calls `mqttClient.setBufferSize(2048)`, which is load-bearing: the `cost_analysis` payload alone is around 870 bytes and PubSubClient silently drops anything larger than its buffer (256 by default, 1024 in the patched header).

### Configuration / first-boot flow

`setup()` has three distinct paths:

- **Fully provisioned.** Connects with stored creds, loads MQTT settings from `Preferences` (namespace `kerotank`), connects to the broker, subscribes to all four topics, builds screens 1 to 5 and starts on screen 1.
- **WiFi up but MQTT unconfigured** (`mqtt_broker` or `mqtt_user` blank). Screens 1, 2, 3 and 5 are never built, because with no broker they would only ever show zeros. `create_mqtt_setup_screen()` stands in as screen 0 and displays the device's own settings URL. Screen 4 (weather) still works standalone and stays in the rotation; if weather is also unconfigured the rotation timer is paused so screen 0 stands alone. Recovery is by reboot, which `handle_settings_save()` already performs after saving. This state triggers **only** on blank config, never on a failed connection, since telling the user to reconfigure would be wrong advice during a broker outage.
- **Unprovisioned / WiFi failed.** Shows the WiFi setup screen, starts WiFiManager's captive portal on `DEFAULT_CAPTIVE_SSID` with extra parameters for MQTT broker/port/user/pass, persists them to `Preferences`, then hangs on the "power off and on" screen. The device intentionally does **not** auto-continue after first config, it requires a manual power cycle. Don't "fix" this without understanding why; the WiFiManager portal leaves the network stack in a state where the subsequent MQTT connect is unreliable.

The settings web server starts as soon as WiFi is up, before MQTT config is even loaded. That ordering is load-bearing: it is what makes the URL on the MQTT setup screen reachable.

### Setup screens

Both setup screens are rendered by `build_setup_content()` into a centred flex column, so neither needs hand-tuned pixel offsets. Neither the portal SSID nor either address is hardcoded: the SSID comes from `DEFAULT_CAPTIVE_SSID` and the addresses from `WiFi.softAPIP()` and `WiFi.localIP()`. The WiFi screen is drawn from `wm.setAPCallback()` because that is the only moment `softAPIP()` returns a real address rather than `0.0.0.0`; `WM_DEFAULT_PORTAL_IP` is the documented fallback before then.

### Unbuilt-screen guards

Because screens 1, 2, 3 and 5 may never be built, anything that walks screen widgets must tolerate null pointers. `update_screen1..5()` guard on their screen pointer, and `update_one_status_bar()` and `apply_leak_to()` guard on a widget pointer. The 1Hz status bar timer runs regardless of which screens exist, so a new sweep over screen widgets needs the same treatment.

## Hardware Pin Map (CYD)

Defined at the top of the sketch — these match the CYD board and should not need to change:

- Touch: IRQ 36, MOSI 32, MISO 39, CLK 25, CS 33 (on VSPI, separate `SPIClass` from the display)
- Backlight: GPIO 21 (`analogWrite` for PWM dimming)
- Display: 240×320, configured via `TFT_eSPI`'s `User_Setup.h`
