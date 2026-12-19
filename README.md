<p align="center">
<img src="docs/assets/Weighmybru-logo.png" alt="WeighMyBru Dashboard" width="500" height="745"/>
</p>

<p align="center">  <b>The smart coffee scale that doesn't break the bank!<br>https://weighmybru.com</p>
<br>



[![](https://dcbadge.limes.pink/api/server/HYp4TSEjSf)](https://discord.gg/HYp4TSEjSf)
[![License](https://img.shields.io/badge/License-CC%20BY--NC--SA%204.0-lightgrey.svg?style=for-the-badge)](LICENSE)

## What’s different in this fork

This fork is based on a redesign of the WeighMyBru scale hardware. It adapts the [upstream firmware at `f1f3ab7`](https://github.com/031devstudios/weighmybru2/tree/f1f3ab78156534528a8625b7e6510d96633f7a36) to a battery-powered XIAO ESP32S3 build with tactile buttons and a rotated OLED.

- **Button wiring and controls** — The tare and timer pins are swapped from upstream. Left (A, GPIO3) tares on a tap and opens Status on a double-tap. Right (B, GPIO4) controls the timer and sleep, and toggles Wi-Fi from Status. Check the [XIAO wiring diagram](docs/xiao-wiring.svg) and [button guide](#scale-buttons-by-screen) before flashing.
- **USB setup** — Use the [USB configurator](#xiao-usb-configurator) to calibrate, change settings and plot live weight without Wi-Fi. It also works offline. A [Python console](#xiao-setup-over-usb) provides setup and diagnostics.
- **Automatic brew timer** — The timer starts when weight rises above a configurable threshold (2 g by default). Automatic starts leave the StopMyBru relay alone.
- **Battery operation** — The XIAO starts with Bluetooth available and Wi-Fi off by default, dims the display when idle and powers down the OLED and HX711 during [deep sleep](#xiao-esp32s3-battery-operation).
- **Display and load cell** — The XIAO uses a 180° OLED rotation and a reversed default calibration factor. The display keeps weight digits aligned, shows battery percentage when available and switches to minutes and seconds after one minute.

## About WeighMyBru

This project is a smart coffee scale with a webserver hosted on the ESP32-S3.
This scale was designed to be used in conjunction with GaggiMate, but can also be used as a standalone scale. The project is still in a beta phase and is actively being worked on. Please head over to the [Discord](https://discord.gg/HYp4TSEjSf) server for more info. This scale was inspired by [EspressiScale](https://www.espressiscale.com) but with a non-custom PCB approach. The idea is to be low-cost, easily sourcable scale.

<br>
<br>
<p>
<img src="docs/assets/dashboard.jpg" alt="WeighMyBru Dashboard" width="250" />
<img src="docs/assets/weighmybru.jpg" alt="WeighMyBru Dashboard" width="700" />
</p>

## Documentation

The documentation, build video guide, flashing software etc. can be found on the website. 

[WeighMyBru Guides](https://weighmybru.com/guides/)

## Features

- Webserver via WiFi
- Bluetooth connectivity to GaggiMate
- Calibration via webserver
- Real-time flowrate display
- Adjustable decimal point readings
- Different modes for to cater for espresso and pour-overs

## Scale buttons by screen

**A** is the left button (Tare, GPIO3). **B** is the right button (Timer / Sleep, GPIO4). Both the XIAO and SuperMini use these controls. If a gesture appears in both columns, use either button.

| Screen or state | Left (A) | Right (B) | Action |
| --- | --- | --- | --- |
| Home (weight and timer) | Tap | — | Reset the timer and zero the scale. Dashes appear while taring. Wait for 0.0 before pouring. |
| Home | Double-tap | — | Open Status without taring. Check the HX711, Bluetooth connection, and Wi-Fi status or IP address. |
| Home | Hold for 0.5 s or longer | — | No action. Release and tap to tare. |
| Home, timer idle | — | Tap | Start the timer and send the ON command to a paired StopMyBru relay. |
| Home, timer running | — | Tap | Pause the timer and send the relay OFF command. |
| Home, timer paused | — | Tap | Reset the timer to zero and send the relay OFF command. Tap again to start a new timer. |
| Home, any timer state | — | Hold for 1 s | Start the 4-second sleep countdown. |
| Status | Press and release | — | Return to Home without taring. |
| Status | — | Press | Toggle Wi-Fi on or off. Holding B here won’t start the sleep countdown. |
| Screen dimmed | Press | Press | Restore brightness. The button still performs its usual action. |
| Manual sleep countdown | — | Release, then tap again | Cancel sleep. |
| Automatic sleep countdown | Press | Press | Cancel sleep. B leaves the timer alone. A still performs its usual action. |
| Deep sleep | — | Tap | Wake the scale without starting the timer. If B was held through shutdown, release it first. |
| Startup or wake | Hold during boot | — | **Clear saved Wi-Fi credentials.** |

For a double-tap, press A again within 350 ms of the first release. For a single tap, the scale waits about 1.5 seconds after release before zeroing. The scale stays awake while Status is open or the timer is running.

## XIAO ESP32S3 battery operation

The `esp32s3-xiao` build starts weighing and advertising over Bluetooth with Wi-Fi off by default. Existing Wi-Fi and auto-sleep preferences take precedence.

- **[Tactile switches](docs/xiao-wiring.svg)** — Connect normally open momentary switches from D2 (left, Tare) to GND and D3 (right, Timer / Sleep) to GND. Both inputs use internal pull-ups and read LOW when pressed. Leave 3V3 off the switches.
- **Automatic timer** — The timer starts when weight rises above the start weight (default 2 g). Set it under **Automatic timer** in the configurator from 0.1 to 1000 g in 0.1 g steps. To time a pour, put the empty cup on the scale, tap Tare, and wait for zero. Tap Timer to pause and again to reset. Resetting with weight still on the scale waits for a new crossing above the selected weight. Automatic starts do not switch on the StopMyBru relay.
- **Wi-Fi** — Use the [Status screen](#scale-buttons-by-screen) to turn on Wi-Fi. With no saved network, join `WeighMyBru-AP` and open `http://192.168.4.1`. Wi-Fi and StopMyBru use the same radio. Turning on Wi-Fi lasts until sleep, reset, or you toggle it off. If older firmware saved Wi-Fi as on, turn it off once to use this behavior.
- **Display** — The OLED dims after 30 seconds. A 0.2 g change, a button press, or starting the brew timer restores normal contrast.
- **Auto Sleep** — Defaults to 5 minutes with a 1 g drift allowance when an HX711, OLED, or battery divider is detected. A bare USB board stays awake by default. Change these settings on the web settings page. A running brew timer keeps the scale awake. Significant weight changes or using the controls during an automatic countdown cancel it.
- **Battery** — The voltage input expects a 1:1 divider on D8 / GPIO7. Without one the firmware skips battery shutdown. With one, it checks for a reading below 3.2 V before radio startup and for five consecutive low filtered readings during operation. Verify the voltage on the calibration page against a meter.

### XIAO USB configurator

Open the [USB configurator](https://alustig3.github.io/weighmybru2/) in desktop Chrome with Web Serial enabled. For offline use, download [configurator.html](website/configurator.html) and open it locally. The page has no external dependencies and runs without a web server. Use the matching XIAO firmware. No filesystem upload is needed for this page.

- **USB** — Wake the scale, close any serial monitor, select **Connect USB**, and choose the ESP32 USB JTAG/serial device. Disconnect when finished so the live readings stop keeping the scale awake.
- **Live plot** — The graph opens when you connect. Select the last 15, 30, 60, or 120 seconds. Pause freezes only the graph. Resume returns to the latest readings. Clear removes the plotted history without taring the scale. The Hz indicator measures incoming readings. The scale sends each fresh HX711 reading over USB with a timestamp. Faster polling is active only during streaming.
- Use USB for live weight and voltage, tare, calibration, timer start weight, auto-sleep, filtering, and Wi-Fi credentials. Bluetooth remains available for coffee apps.

### XIAO setup over USB

Wake the scale and close other serial monitors. From the project directory, install pyserial and run the helper with Python 3.

```sh
python -m pip install pyserial
python usb_setup.py
```

The helper automatically selects a single ESP32 USB Serial/JTAG device. To select a specific board, run `python -m serial.tools.list_ports` and pass the port name to `python usb_setup.py <port>`.

- Enter `status` to read the weight, calibration factor, Wi-Fi mode and IP.
- Enter `wifi on` to use the saved network or start the open setup network. Enter `join` to connect directly to a 2.4 GHz network. The helper prompts for the name and hides the password. The scale saves credentials after a successful connection. Open the returned IP over HTTP from the same network.
- To check weak reception, enter `wifi scan` while the setup network is active with no clients. It reports the number of nearby 2.4 GHz networks and the strongest signal in dBm. A less negative reading means stronger reception. Use `wifi channel 1`, `wifi channel 6` or `wifi channel 11` to test another channel for this session.
- To calibrate, empty the platform, enter `tare`, then place a known mass on the scale and wait for it to settle. For a 100 g mass, enter `calibrate 100`. This replaces the saved factor. Check the result with `status`.
- Enter `quit` to close the console. Wi-Fi stays active until sleep, reset or `wifi off`.

### Checking power on an assembled scale

Measure current at the battery with USB disconnected. Record the current with the screen active, after dimming, with Wi-Fi enabled, and in deep sleep. Check GPIO6 (D5) is high during sleep. Measure the voltage between E+ and E− on the HX711 module. If excitation stays on, check whether the bridge is wired to a permanent supply. After wake, verify tare and a known weight, then confirm the Bluetooth client reconnects.

Run the idle timing tests from the repository root with a host C++ compiler.

```sh
c++ -std=c++11 -Iinclude test/idle_tracker/test_main.cpp -o /tmp/bru-idle-test && /tmp/bru-idle-test
```

## GaggiMate

GaggiMate now fully supports WeighMyBru scale.

[GaggiMate](https://github.com/jniebuhr/gaggimate)

## Installation

Installation instructions are currently under development, for now follow the [link](https://031devstudios.github.io/weighmybru-docs/#/installation/flashing) for step-by-step installation instructions. Additionally, a video is available on [YouTube](https://www.youtube.com/watch?v=O5SP40Liuq0)

```
  this project requires VSCode with PlatformIO extension installed
```

### Important: Filesystem Upload Required

After uploading the firmware, you **must also upload the filesystem** for the web interface to work:

```bash
# Upload filesystem (required for web interface)
pio run -t uploadfs

# Or use the specific environment for your board
pio run -e esp32s3-supermini -t uploadfs  # For ESP32-S3 Supermini
pio run -e esp32s3-xiao -t uploadfs       # For XIAO ESP32S3
```

**Without the filesystem upload:**
- The device will function normally for scale operations
- The web interface will be unavailable
- You'll see a clear message explaining how to fix this issue

### 🌐 Web-Based Installation (Recommended)

For beginners, we now support **ESP32 Web Tools** for easy browser-based installation:

1. **Visit [weighmybru.com](https://weighmybru.com)** 
2. **Connect your ESP32 board** via USB
3. **Click "Install Firmware"** and select your board:
   - ESP32-S3 Supermini
   - XIAO ESP32S3
4. **Follow the prompts** - no software installation required!

**Benefits:**
- ✅ No need to install VS Code or PlatformIO
- ✅ Automatic latest firmware version
- ✅ Complete installation (firmware + filesystem)
- ✅ Works on any modern browser (Chrome, Edge, Opera)
- ✅ Version checking and device information

For advanced users or development, continue with the PlatformIO instructions below.

## Bill Of Materials (BOM)

| Qty |           Item                      | Amazon Link | Aliexpress Link |
| --- | ----------------------------------- | -----------------------| --------------- |
|  1  | 500g Mini Loadcell (I-shaped)       | https://a.co/d/6kvxZ0H | https://www.aliexpress.us/item/3256810229632696.html |
|  1  | HX711                               | https://a.co/d/3KiYRkA | https://www.aliexpress.us/item/3256806665065792.html |
|  1  | ESP32-S3-Supermini Board            | https://a.co/d/6289vbS | https://www.aliexpress.us/item/3256806649605779.html |
|  2  | Capacitive Touch Pads               | https://a.co/d/014di6l | https://www.aliexpress.us/item/3256806118244119.html |
|  1  | 0.91" SSD1306 OLED Display          | https://a.co/d/9UClWku | https://www.aliexpress.us/item/3256807486098308.html |
|  1  | 800mAh Li-ion Battery               | https://a.co/d/gbr1Yft | https://www.aliexpress.us/item/3256809665395688.html |
|  1  | JST-PH 2.0 Male Connector           | https://a.co/d/3BZGuHW | https://www.aliexpress.us/item/3256808498055527.html |
|  1  | 5mm Slide Switch                    | https://a.co/d/9KRqMyF | https://www.aliexpress.us/item/3256808144255016.html |
|  1  | Hookup Wire (Various Colors)        | https://a.co/d/1Fs8os9 |  |
|  2  | M3x5x4 Heat Set Inserts             | https://a.co/d/bnQD7Iu |  |
|  16 | M1.7x4 Self Tapping Screws          | https://a.co/d/1np5Nes | https://www.aliexpress.us/item/2255800110173778.html |
|  4  | M3x12 Button Head Screws            | https://a.co/d/iqM3d6E | https://www.aliexpress.us/item/3256807424674896.html |
|  2  | 100K ohm 1% 1/4w resistors          | https://a.co/d/3R0YmGM |  |
|  4  | Self-Adhesive Rubber Feet           | https://a.co/d/0q9TRmR |  |
|  1  | Double Sided Tape (To hold Battery) | https://a.co/d/gM5SWwH |  |



## Printed Parts (Found in CAD Folder)

| Qty |           Item                    | 
| --- | ----------------------------------|  
|  1  | Bottom*                           |  
|  1  | Top                               |
|  1  | ESP32 Clamp                       |
|  1  | Screen Clamp                      |
|  4  | M2 Washers (Used for HX711)       |

\* Bottom has 2 options - The supported option has engineered supports, while the standard option requires you to slice with your own supports.
