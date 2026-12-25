<h1 align="center">esp-glowclock</h1>

<p align="center">
  Seven-segment clock built from warm-white COB LED strips.<br>
  ESP32-C3, DS3231, 74HC595 and a 2x18650 UPS for backup power.
</p>

<p align="center">
  <img alt="ESP32-C3" src="https://img.shields.io/badge/ESP32--C3-SuperMini-E7352C?logo=espressif&logoColor=white">
  <img alt="Arduino" src="https://img.shields.io/badge/Arduino-framework-00979D?logo=arduino&logoColor=white">
  <img alt="PlatformIO" src="https://img.shields.io/badge/PlatformIO-supported-F5822A?logo=platformio&logoColor=white">
  <img alt="C++" src="https://img.shields.io/badge/C%2B%2B-11-00599C?logo=cplusplus&logoColor=white">
  <img alt="RTC" src="https://img.shields.io/badge/RTC-DS3231-2E7D32">
  <img alt="Drivers" src="https://img.shields.io/badge/drivers-74HC595%20%2B%20ULN2803A-6A1B9A">
  <img alt="Power" src="https://img.shields.io/badge/backup-2x18650-1565C0">
  <img alt="Time sync" src="https://img.shields.io/badge/time-NTP%20%2B%20DS3231-0288D1">
  <img alt="Status" src="https://img.shields.io/badge/hardware%20test-pending-FBC02D">
</p>

<p align="center">
  <img src="docs/wiring.png" alt="Wiring schematic" width="900">
</p>

<p align="center">
  <a href="#features">Features</a> |
  <a href="#hardware">Hardware</a> |
  <a href="#power">Power</a> |
  <a href="#build-and-flash">Build</a> |
  <a href="#usage">Usage</a> |
  <a href="#battery-operation">Battery</a> |
  <a href="#status">Status</a>
</p>

---

## Features

| | |
|---|---|
| **Time** | DS3231 as the time source, NTP sync at boot and once a day on mains power, Kyiv time zone with automatic summer time |
| **Format** | 24 h or 12 h, optional leading zero, colon blinks at 1 Hz |
| **Modes** | Normal, Night, Auto brightness, Seconds, Temperature, Economy |
| **Brightness** | 10 steps on a gamma 2.2 curve, adjustable maximum duty (default 85 %) |
| **Backup** | Switches to battery mode after a power loss and back when power returns |
| **Safety net** | Blinking `--:--` if the DS3231 lost its time, power-on self-test of all 29 strips |
| **Memory** | Settings are kept in flash through power loss |

## Hardware

| Part | Role |
|---|---|
| ESP32-C3 SuperMini | controller |
| 4x 74HC595 | shift registers, one per digit, chained |
| 4x ULN2803A | current drivers for the strips |
| DS3231 module | real-time clock and temperature sensor |
| 2x18650 UPS module, 5 V output | power and battery backup |
| LDR + 10 k | ambient light sensor |
| 3 buttons | MODE, UP, DOWN |

Full parts list: [BOM.csv](BOM.csv). The display is built on a 210 x 100 mm perfboard with 29 mm strips.

### Pins

| ESP32-C3 pin | Function |
|---|---|
| GPIO10 | DATA, SER of the first 74HC595 |
| GPIO20 | CLK, SRCLK |
| GPIO21 | LATCH, RCLK |
| GPIO8 | OE, active low, PWM brightness, 10 k pull-up to 3V3 |
| GPIO6 / GPIO7 | SDA / SCL of the DS3231 |
| GPIO4 | LDR divider (ADC) |
| GPIO5 | mains sense, high = USB power present |
| GPIO0 / GPIO1 / GPIO3 | buttons MODE / UP / DOWN to GND |

### Shift register chain

DATA goes into U1 (digit 1), and each chip passes its Q7' on to the next one: U1, U2, U3, U4. The first byte shifted ends up in the last chip, so the firmware sends digit 4 first and digit 1 last, MSB first. Inside a digit byte:

| Bit | Output | Segment |
|---|---|---|
| 0 | Q0 | a (top) |
| 1 | Q1 | b (upper right) |
| 2 | Q2 | c (lower right) |
| 3 | Q3 | d (bottom) |
| 4 | Q4 | e (lower left) |
| 5 | Q5 | f (upper left) |
| 6 | Q6 | g (middle) |
| 7 | Q7 | colon (only in the byte of digit 2) |

Each strip gets +5 V through a 22-27 ohm resistor, and its cathode goes to a ULN2803A output. The 74HC595 chips run from 3V3 (pins 16 and 10 tied together), the ULN2803A chips from +5V on pin 10.

## Power

UPS+ goes through the slide switch SW4 to the +5V rail, UPS- goes to GND. The USB-C connector on the UPS module is only the charging input. C1 (470 uF) sits next to the strips.

Mains sense: VBUS of the UPS input goes through 12 k / 22 k to GPIO5. It is optional, without it the clock never sees a power loss.

> [!IMPORTANT]
> Check that the UPS module outputs 5 V with a multimeter before connecting anything.

> [!WARNING]
> The USB port of the ESP32-C3 is for flashing only. Switch the UPS off (SW4 and the charger) before plugging in the USB cable, some SuperMini clones feed 5 V back into the board.

## Build and flash

1. Copy `firmware/main/config.example.h` to `firmware/main/config.h` and fill in your Wi-Fi name and password. The file is in `.gitignore`. With an empty SSID Wi-Fi stays off and the clock runs from the DS3231.
2. Install the **RTClib** library by Adafruit.
3. Flash:
   - **Arduino IDE:** open `firmware/main/main.ino`, board `ESP32C3 Dev Module`, set `USB CDC On Boot` to `Enabled`.
   - **PlatformIO:** open the repository folder and run `pio run -t upload`.
4. Open the serial monitor at 115200 baud to see the log.

Pins, timings, brightness curve and light sensor limits are in `firmware/main/hw_config.h`. Time zone, NTP server and maximum duty are in `config.h`.

## Usage

### Modes

MODE (short press) cycles through:

| # | Mode | What it shows |
|---|---|---|
| 1 | Normal | HH:MM |
| 2 | Night | lowest brightness, steady colon; can also start by itself from 23:00 to 07:00 |
| 3 | Auto | brightness follows the light sensor, UP and DOWN shift the level |
| 4 | Seconds | MM:SS |
| 5 | Temperature | DS3231 reading, for example `23°C` |
| 6 | Economy | display off, any button fades it in over 10 s, it stays on for 10 s and fades out over 15 s |

A second press during the Economy fade-in jumps to the selected brightness. UP and DOWN change the brightness level, holding repeats.

### Setting the time

Hold MODE for 2 s. The field being edited blinks. UP and DOWN change the value, a short MODE press moves to the next field:

| Field | Display |
|---|---|
| Hours | HH:MM, hours blink |
| Minutes | HH:MM, minutes blink |
| 12 / 24 h | `12` or `24` |
| Leading zero | sample time `01:00` or ` 1:00` |
| Night schedule | `-- 1` on, `-- 0` off |

After the last field everything is saved and the time is written to the DS3231. If no button is pressed for 30 s the menu closes without saving.

### Self-test

Hold UP and DOWN together while powering on. The clock lights the 29 strips one by one (400 ms each, the serial log names each one), then all together for 3 s.

## Battery operation

When USB power disappears for 2 s the clock goes into Economy mode and the MODE button is locked. After the display fades out the board goes into deep sleep. Buttons wake it up, and a timer wakes it every 30 s to check the mains pin, so the previous mode comes back after power returns. Wi-Fi is never used on battery.

> [!NOTE]
> The firmware keeps the internal pull-ups on GPIO0, GPIO1 and GPIO3 during deep sleep, but this depends on the core version. If the clock wakes up on its own or the buttons do not wake it, add 100 k resistors from these pins to 3V3.

The `MAX_DUTY_PERCENT` limit keeps the load on the UPS module in check.

## Repository layout

```
firmware/main/    sketch and headers
docs/wiring.png   wiring schematic
BOM.csv           parts list
platformio.ini    PlatformIO project
```

## Status

The firmware logic (bit order, font, modes, menu, economy cycle, sleep logic) was checked in a host-side simulation. It has not been run on the real board yet, so the light sensor limits (`LDR_DARK_RAW`, `LDR_BRIGHT_RAW`) and the strip resistor values need to be tuned on the finished clock.
