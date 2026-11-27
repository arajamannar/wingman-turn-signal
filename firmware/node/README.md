# Wingman sensor node firmware (v1)

Firmware for the four BLE sensor nodes: left wrist band, right wrist band, helmet clip and handlebar node. It is one Arduino sketch. The role is picked at build time. Every node is a BLE peripheral, and the rear unit is the only central.

> **Status:** compiles for all four roles. Nothing has run on real hardware yet. See [Still to test on hardware](#still-to-test-on-hardware).

| Role | `WM_ROLE` | Board | Advertised name | Data characteristic |
|---|---|---|---|---|
| Left wrist band | 1 | XIAO nRF52840 Sense | `Wingman-WL` | `imu` (wm_imu_batch, notify) |
| Right wrist band | 2 | XIAO nRF52840 Sense | `Wingman-WR` | `imu` |
| Helmet clip | 3 | XIAO nRF52840 Sense | `Wingman-HM` | `imu` |
| Handlebar node | 4 | XIAO nRF52840 | `Wingman-BAR` | `bar` (wm_bar_state, notify) + `haptic` (write) |

The default role, used when `WM_ROLE` isn't given, is 1. It's set in `wm_config.h`.

## Files

| File | What it does |
|---|---|
| `node.ino` | Setup and main loop, plus the 2-minute sleep timer |
| `wm_config.h` | Role selection and every tunable value: BLE timing, sleep, LED, IMU wake threshold, MPR121 thresholds and filters, DRV2605L effect IDs |
| `wingman_protocol.h` | Shim that includes `../common/wingman_protocol.h`, the shared protocol |
| `ble_link.*` | Bluefruit peripheral: service, characteristics, advertising, connection-parameter requests |
| `power.*` | Battery voltage and percentage, status LED, System OFF with each role's wake pins |
| `imu_node.*` | LSM6DS3TR-C register driver, 52 Hz sampling, scaling, batching, wake-on-motion setup |
| `axis_map.h` | **The only place to fix axes**: chip-to-board and board-to-body tables for each role, checked at compile time |
| `bar_node.*` | MPR121 register driver, button debounce, wm_bar_state notifications, DRV2605L patterns |
| `i2c_regs.h` | Small Wire register helpers that report errors |

## Build and flash

Toolchain:

| Component | Version |
|---|---|
| arduino-cli | 1.6.0 |
| Core `Seeeduino:nrf52` (Adafruit nRF52 based, not the mbed core) | 1.1.13 |
| Adafruit Bluefruit nRF52 Libraries (bundled with the core) | 0.21.0 |
| Wire (bundled with the core) | 1.0 |
| Adafruit DRV2605 Library (handlebar only) | 1.2.4 |
| Adafruit BusIO (dependency of the DRV2605 library) | 1.17.4 |

The IMU and MPR121 are driven through their registers directly, so they need no libraries.

One-time setup:

```sh
arduino-cli config add board_manager.additional_urls https://files.seeedstudio.com/arduino/package_seeeduino_boards_index.json
arduino-cli core update-index
arduino-cli core install Seeeduino:nrf52
arduino-cli lib install "Adafruit DRV2605 Library"
```

FQBNs:

- Roles 1–3: `Seeeduino:nrf52:xiaonRF52840Sense`. A role 1–3 build for any other board stops with an `#error`.
- Role 4: `Seeeduino:nrf52:xiaonRF52840`

Compile. Run these from the repo root. Each role gets its own build path, so the cached objects of one role are never reused for another.

```sh
# Left wrist band
arduino-cli compile -b Seeeduino:nrf52:xiaonRF52840Sense --build-property "compiler.cpp.extra_flags=-DWM_ROLE=1" --build-path firmware/node/build/wl  firmware/node
# Right wrist band
arduino-cli compile -b Seeeduino:nrf52:xiaonRF52840Sense --build-property "compiler.cpp.extra_flags=-DWM_ROLE=2" --build-path firmware/node/build/wr  firmware/node
# Helmet clip
arduino-cli compile -b Seeeduino:nrf52:xiaonRF52840Sense --build-property "compiler.cpp.extra_flags=-DWM_ROLE=3" --build-path firmware/node/build/hm  firmware/node
# Handlebar node
arduino-cli compile -b Seeeduino:nrf52:xiaonRF52840      --build-property "compiler.cpp.extra_flags=-DWM_ROLE=4" --build-path firmware/node/build/bar firmware/node
```

Flash: add `-u -p <port>` to the same command, for example `-u -p COM7` on Windows or `-u -p /dev/ttyACM0` on Linux. `arduino-cli board list` shows the port. Upload goes through the UF2/serial DFU bootloader. If the port doesn't show up, the node is probably in System OFF. Double-tap the reset button to enter the bootloader, then upload to the port that appears.

Debug output: add `-DWM_DEBUG=1` to the same `extra_flags` value, for example `"compiler.cpp.extra_flags=-DWM_ROLE=3 -DWM_DEBUG=1"`. Logs go to the USB serial port at 115200 baud. Leave debug off for battery builds.

The shared header is included with the relative path `../common/wingman_protocol.h`, and arduino-cli 1.6.0 resolves it. If an older builder copies the sketch away and that path breaks, add the header's folder to the include path. Use the absolute path of your checkout:

```sh
--build-property "compiler.cpp.extra_flags=-DWM_ROLE=1 -I/abs/path/to/Dolly/firmware/common"
```

Then change the include in `firmware/node/wingman_protocol.h` to `#include <wingman_protocol.h>`.

### Compile results (arduino-cli 1.6.0, core 1.1.13, `--warnings all`)

| Role | Flash | RAM (globals) | Warnings |
|---|---|---|---|
| 1 WL | 122 576 B (15 %) | 14 580 B (6 %) | 0 |
| 2 WR | 122 576 B (15 %) | 14 580 B (6 %) | 0 |
| 3 HM | 122 576 B (15 %) | 14 580 B (6 %) | 0 |
| 4 BAR | 124 068 B (15 %) | 14 744 B (6 %) | 0 |

The limits are 811 008 B of flash and 237 568 B of RAM. Most of this is the core and SoftDevice glue: Bluefruit, TinyUSB, LittleFS.

## BLE

There is one service, `WM_SERVICE_UUID`, with these characteristics:

| Characteristic | Properties | Content |
|---|---|---|
| role `WM_ROLE_UUID` | read | `uint8_t`, 1–4 |
| config `WM_CONFIG_UUID` | write | `wm_config`. Ignored unless `version == WM_PROTOCOL_VERSION`. IMU nodes accept `imu_rate_hz` of 26, 52 or 104 (0 = keep). The bar node has nothing to configure in v1. |
| imu `WM_IMU_UUID` (roles 1–3) | notify | `wm_imu_batch`, 68 B |
| bar `WM_BAR_UUID` (role 4) | notify | `wm_bar_state`, 12 B |
| haptic `WM_HAPTIC_UUID` (role 4) | write, write without response | `uint8_t wm_haptic` |

- **Advertising:** flags plus the 128-bit service UUID go in the advertising packet. The name goes in the scan response, because both together don't fit in 31 bytes, so the rear unit must scan actively or match on the UUID. Interval: 20 ms for the first 30 s, then 1 s. Advertising restarts after a disconnect.
- **Connection:** one central. About 0.25–1 s after connecting, the node requests 2M PHY, then a data length update, then an MTU of 185, then a connection interval of 15 ms (bar) or 30 ms (IMU nodes). Slave latency is 0 and the supervision timeout is 2 s. The same interval is published as the preferred connection parameters. The central can still choose other values.
- **Security:** none in v1. All characteristics are open. Bonding is a TODO.
- **IMU nodes:** these sample only while the central is subscribed to `imu`. Otherwise the IMU is powered down. Each notification carries 5 samples at 52 Hz, about 10 per second. `seq` increments once per batch, so a dropped notification shows as a gap. `t_ms` is the node's `millis()` at the first sample. `flags` bit0 is set when any sample in the batch came from a failed or late IMU read. That sample repeats the last good one, so the 52 Hz cadence holds.
- **Bar node:** sends `wm_bar_state` at once when the button or touch bits change. When a grip value moves by at least 4 counts it also sends early, at most every 10 ms. Otherwise it sends every 50 ms (20 Hz). `seq` increments per notification sent.

## Wearing orientation and axes

All IMU data is rotated into the protocol frame before sending: **x = forward, y = left, z = up**. At rest, the axis pointing up reads +1 g.

**Board frame** of the XIAO nRF52840 Sense (used in `axis_map.h`):

- +Xb points toward the USB-C connector.
- +Zb points out of the top side, the side with the shield can and the RGB LED.
- +Yb points left when you look at the top side with the USB-C connector pointing away from you.

The mounting of the LSM6DS3TR-C relative to this frame is **assumed** to be identity. Check it first; see the bench test below.

| Role | How it is worn | Board → body |
|---|---|---|
| Wrist bands (L and R) | Pod on the **back of the wrist**, top side away from the skin, **USB-C toward the fingers**. Reference pose: hands on the bar, forearm pointing forward, back of the wrist up. | x = Xb, y = Yb, z = Zb (identity) |
| Helmet clip | On the **left helmet strap**, top side facing outward (away from the head), **USB-C pointing down**. | x = −Yb, y = +Zb, z = −Xb |

To correct an axis, edit only `axis_map.h`. Change `WM_SENSOR_TO_BOARD` if the chip mounting is wrong (this affects all roles), or change the role's `WM_BOARD_TO_BODY_*` row if a wearing orientation is wrong. A `static_assert` rejects any map that is not a proper rotation, since a mirrored map would flip the gyro's sense.

**Bench test for the chip mounting.** Build with `WM_DEBUG=1`, or log the notifications from a BLE app, using a wrist build:

1. Lay the board flat, top side up. Expect az ≈ +8192 (+1 g) and ax, ay ≈ 0.
2. Point the USB-C end straight up. Expect ax ≈ +8192.
3. Stand the board on its right-hand edge, so its left edge points up. Expect ay ≈ +8192.
4. Lay it flat again and turn it counter-clockwise, seen from above. Expect gz > 0.

## Handlebar node wiring

XIAO nRF52840 (non-Sense), 300 mAh LiPo on the BAT pads.

| XIAO pin | Connects to | Notes |
|---|---|---|
| D1 | Left thumb button → GND | Internal pull-up. Wakes the node from System OFF |
| D2 | Right thumb button → GND | Internal pull-up. Wakes the node from System OFF |
| D3 | MPR121 IRQ | Open drain, internal pull-up. A low level triggers an immediate read |
| D4 (SDA) / D5 (SCL) | MPR121 + DRV2605L I²C | Pull-ups on the breakouts, 400 kHz |
| 3V3 / GND | MPR121, DRV2605L VIN | MPR121 ADDR tied to 3V3 → 0x5B. DRV2605L fixed at 0x5A |
| — | MPR121 E0 | Left grip foil, via thin shielded cable with the shield to GND |
| — | MPR121 E1 | Right grip foil, same |
| — | DRV2605L OUT+ / OUT− | 10 mm ERM coin motor |

Grip tuning is in `wm_config.h`: touch and release thresholds of 8 and 4, debounce of 2 samples, 4 ms electrode sampling, auto-configuration limits for 3.3 V, and slow baseline tracking toward touch with tracking frozen while touched. `grip_l` and `grip_r` are the baseline minus the filtered value, clamped at 0. `WM_GRIP_L_TOUCHED` and `WM_GRIP_R_TOUCHED` come from the MPR121 touch status. If the MPR121 is missing or fails, `buttons` has `WM_BAR_SENSOR_ERR` set, grips read 0, and the node retries every 5 s.

Haptic patterns use the TI ERM ROM library 1, open loop:

| Code | Pattern | DRV2605L effects |
|---|---|---|
| TICK (1) | short sharp click | 4 "Sharp Click 100 %" |
| CONFIRM (2) | double click | 10 "Double Click 100 %" |
| SENSOR_LOST (3) | long buzz | 16 "1000 ms Alert 100 %" |
| PAIRED (4) | triple click | 12 "Triple Click 100 %" |
| LOW_BATTERY (5) | two long buzzes | 15 "750 ms Alert 100 %", 300 ms wait, 15 |

Writes are queued, up to 3 waiting. A pattern starts when the previous one has finished. The driver stays in standby between patterns.

## Status LED

The onboard RGB LED is active low on P0.26, P0.30 and P0.06. It only gives very short flashes (4 ms), which look dim.

| What you see | Meaning |
|---|---|
| Blue flash every 1 s | Advertising, waiting for the rear unit |
| Green flash every 5 s | Connected |
| Red double flash every 4 s | Battery below 10 % |
| Nothing | System OFF (asleep) |

## Battery

`PIN_VBAT` (P0.31) is read through the onboard 1 MΩ / 510 kΩ divider. It uses the 2.4 V internal ADC range, 12 bits, 40 µs acquisition and 8 averaged samples, and is read every 10 s. A simple LiPo curve maps the voltage to a percentage, from 3.3 V = 0 % to 4.2 V = 100 %. `VBAT_ENABLE` (P0.14) is held low all the time. This keeps P0.31 at no more than about 1.4 V, which is Seeed's recommended safe state while charging, and costs about 2.8 µA. `PIN_CHARGING_CURRENT` (P0.13, charger HICHG) is driven low, which selects 100 mA charging.

## Sleep and wake

- When no central has been connected for **2 minutes**, counted from boot or the last disconnect, the node stops advertising and enters **System OFF**. Waking up is a full reset, and the node starts advertising again.
- **Handlebar:** either thumb button (D1 or D2, sense low) wakes it.
- **Wrist bands and helmet clip:** the LSM6DS3TR-C wake-up interrupt wakes them. Before System OFF the IMU is switched to accelerometer-only, 12.5 Hz low-power mode, ±2 g, with the high-pass filtered wake-up threshold `WM_IMU_WAKE_THS` = 4 × 31.25 mg = 125 mg. The interrupt is latched and routed to INT1. INT1 is confirmed from the Seeed variant (`PIN_LSM6DS3TR_C_INT1`, D18 = P0.11) and configured as a sense-high wake pin. The IMU supply pin (`PIN_LSM6DS3TR_C_POWER`, D15 = P1.08, high drive) keeps its level in System OFF. If the IMU doesn't respond before sleep, motion wake is not possible. The node then wakes only from the reset button or from plugging in USB.
- The reset button always restarts any node. On the nRF52840, plugging in USB (VBUS) also wakes it from System OFF.


## Still to test on hardware

1. **Axes:** run the bench test above, then a ride with each worn node, and correct `axis_map.h`.
2. **IMU wake:** System OFF current on a Sense node, with the IMU in low-power mode plus the divider. The target is well under 100 µA. Also check that wrist and helmet motion wakes the node and that a node lying still on a table stays asleep. Tune `WM_IMU_WAKE_THS`.
3. **Unused Sense parts:** the QSPI flash (P25Q16H) is left in standby, not deep power-down. Measure it and add a deep power-down command if it matters. The PDM mic supply is driven off.
4. **BLE with the rear unit:** check that the 2M PHY, MTU 185, data length and 15/30 ms intervals are actually accepted by the ESP32-S3 NimBLE central. Read them back with `WM_DEBUG=1`. Check notification loss under 1 % with all four nodes connected for 1 h (bring-up test 7).
5. **Button latency:** 20 ms debounce, 5 ms polling and a 15 ms interval should fit the 60 ms button-to-light budget. Measure it with high-speed video.
6. **Grip pads on the real bar:** check auto-configuration with foil, tape and cable. Look at the OOR / ACFF log with `WM_DEBUG=1`. Then tune the touch and release thresholds, debounce and baseline tracking with and without gloves, wet, and over rough road (bring-up test 8).
7. **Haptics:** check that the coin motor's feel suits the effect choice. Consider DRV2605L auto-calibration and the rated and clamp voltage for the actual motor. The library default is open-loop ERM with about 3 V peak.
8. **Battery reading:** calibrate against a multimeter. Check the 10 % low-battery point and the reading while charging.
9. **Current per mode:** advertising, connected and System OFF, against the power budget: about 2 mA for the bar, about 2.5 mA for the IMU nodes, and sleep under 1 mA (bring-up test 1).
10. **Security:** add pairing and bonding, which the electronics page describes, once the rear unit supports it.
