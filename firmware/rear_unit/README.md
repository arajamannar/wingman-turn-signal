<!-- SPDX-License-Identifier: MIT -->
# Wingman rear unit firmware (v1)

Firmware for the rear unit under the saddle: a Seeed XIAO ESP32S3 Sense that

- connects to the four sensor nodes over BLE (left wrist, right wrist, helmet, handlebar),
- reads its own LSM6DSOX for lean, yaw rate, heading and braking,
- runs the intent model (none / left / right / other hand use) on a 2 s window,
- applies the safety rules around it,
- drives the 50-pixel chain and the two road projectors,
- logs training rides to microSD,
- and sleeps when the bike is parked.

The design it implements is in [`hardware/wingman-electronics.html`](../../hardware/wingman-electronics.html). The behaviour mirrors `sample()` in the browser simulation [`poc/wingman-turn-signal.html`](../../poc/wingman-turn-signal.html).

## What is final and what is a stand-in

| Part | Status |
|---|---|
| Safety logic (`safety.cpp`) | **Final v1 rules**: 0.80 for 250 ms to trigger (0.70 after a shoulder check on that side in the last 4 s), latch, auto-cancel at 60° heading change once lean < 3°, 20 s timeout, thumb buttons always win, hazard, pairing hold, brake light from deceleration with hysteresis, sensor-loss fallback. |
| Intent model (`intent.cpp`) | **Stand-in.** A hand-tuned logistic model over a few features (grip released, time off the grip, forearm elevation, outward swing, shoulder check). It has the same 4 outputs as the planned int8 network and sits behind `IntentModel::predict(const Window&, float out[4])`. Set `WM_USE_TFLITE=1` once the trained model exists; the TODO in `intent.cpp` lists the steps. TFLite is not pulled in by default. |
| Thresholds and tuning | First guesses from the simulation and the datasheets. Everything is in `config.h`, and none of it has been checked on a bike yet. |

## Files

| File | Job | Runs on |
|---|---|---|
| `rear_unit.ino` | setup, fixed-rate scheduler, serial console | core 1 |
| `config.h` | pins, pixel map, IMU axis remap, every threshold | |
| `protocol.h` | includes `firmware/common/wingman_protocol.h` | |
| `ble_central.*` | scan, connect, role check, subscribe, reconnect, pairing, haptic writes | core 0 (tasks `ble_mgr`, `haptic`) |
| `ingest.*` | per-node rings, node-clock mapping, 50 Hz resampled 2 s window, shoulder-check detection | BLE callbacks copy in, core 1 reads |
| `imu.*` | LSM6DSOX 104 Hz, boot calibration, complementary-filter lean, yaw, heading, braking | core 1 |
| `intent.*` | model interface, stand-in model, 50 Hz EMA | core 1, 10 Hz |
| `safety.*` | the rules above | core 1, 50 Hz |
| `lights.*` | pixels, projector PWM, blink phase, haptic tick | core 1, 100 Hz |
| `power.*` | battery, 5 V rail, deep sleep and wake on motion | core 1, 1 Hz |
| `logger.*` | microSD CSV logger | core 0 (task `logger`) |
| `build_config/sdkconfig.h` | build-time NimBLE config override (see Build) | |

BLE callbacks only copy bytes into ingest under a spinlock. All blocking NimBLE calls (scan, connect, discovery) run in the manager task. The control loop never waits on the radio or the card.

## Pins

| XIAO | GPIO | Use |
|---|---|---|
| D0 | 1 | Battery divider midpoint, VBAT / 2 (`analogReadMilliVolts` × 2) |
| D1 | 2 | Left projector, 1 kHz LEDC PWM into AMC7135 VDD |
| D2 | 3 | Right projector, same |
| D3 | 4 | LSM6DSOX INT1, wakes the unit from deep sleep (ext0) |
| D4 / D5 | 5 / 6 | I²C SDA / SCL, LSM6DSOX at 0x6A or 0x6B (both probed) |
| D6 | 43 | Pixel data through the 74AHCT1G125 |
| D7 | 44 | 5 V step-up EN, high = pixel rail on (100 k pull-down on the board) |
| — | 7 / 8 / 9 / 21 | microSD on the Sense board: SCK / MISO / MOSI / CS |

GPIO43/44 are also UART0. The build keeps the default **USB CDC On Boot: Enabled**, so `Serial` is the USB port and those pins stay free. Do not switch CDC off.

## Pixel map

50 × WS2812B-2020, GRB, in chain order. The table is `WM_PIXEL_MAP` in `config.h`. Change it there and nothing else needs editing.

| Index | Segment |
|---|---|
| 0–4 | left outer chevron |
| 5–9 | left middle chevron |
| 10–14 | left inner chevron |
| 15–20 | tail strip, left half (left → right) |
| 21–28 | brake bar (left → right) |
| 29–34 | tail strip, right half (left → right) |
| 35–39 | right inner chevron |
| 40–44 | right middle chevron |
| 45–49 | right outer chevron |

Light behaviour:

- **Blink:** 667 ms period (90 per minute), lit for the first 56 %. In the lit phase the chevrons of the active side light inner → middle → outer, 60 ms apart. The projector on that side is on only during the lit phase.
- **Colours:** amber is R 255 G 90 B 0, scaled by `WM_BRIGHTNESS`. The tail strip is red at 25 %. The brake bar is off normally and full red when braking.
- **Hazard** blinks both sides.
- **Pairing mode:** the brake bar breathes amber.
- **Low battery:** a slow single amber pulse over the tail at boot, then every 30 s.

## IMU mounting

The body frame is x forward, y left, z up. `config.h` says which sensor axis gives each body axis, and with what sign. The default is sensor **Y = up** and **Z = backward** (forward = −Z), which on a right-handed sensor makes **X = right** (left = −X). A `static_assert` refuses mirrored mappings.

At boot the unit spends 2 s learning gyro bias and the gravity direction, so small mounting angles don't matter. **Keep the bike upright and still for 2 s after power-on.**

- If the bike is moving, calibration retries up to 3 times, then falls back to the calibration stored in flash.
- If it leans more than 6° sideways (kickstand), it keeps the stored mounting roll. With nothing stored, it corrects pitch only.

## Build

Tested with:

| Item | Version |
|---|---|
| arduino-cli | 1.6.0 |
| esp32:esp32 core | 4.0.0 |
| NimBLE-Arduino | 2.5.2 |
| Adafruit NeoPixel | 1.15.6 |
| SD, SPI, Wire, Preferences | bundled with the core |

FQBN: `esp32:esp32:XIAO_ESP32S3` (default options: USB CDC on boot enabled, 8 MB flash, default partition).

The IMU is driven over `Wire` directly, so no IMU library is needed.

```sh
arduino-cli core install esp32:esp32@4.0.0 --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli lib install "NimBLE-Arduino@2.5.2" "Adafruit NeoPixel@1.15.6"
```

The build needs two extra include paths. Run from the repository root:

```sh
# bash / macOS / Linux / Git Bash
R="$(pwd)/firmware"
arduino-cli compile -b esp32:esp32:XIAO_ESP32S3 --warnings all \
  --build-property "compiler.c.extra_flags=-I$R/rear_unit/build_config" \
  --build-property "compiler.cpp.extra_flags=-I$R/rear_unit/build_config -I$R/common" \
  firmware/rear_unit
```

```powershell
# PowerShell
$R = (Resolve-Path firmware).Path -replace '\\','/'
arduino-cli compile -b esp32:esp32:XIAO_ESP32S3 --warnings all `
  --build-property "compiler.c.extra_flags=-I$R/rear_unit/build_config" `
  --build-property "compiler.cpp.extra_flags=-I$R/rear_unit/build_config -I$R/common" `
  firmware/rear_unit
```

Flash: add `-u -p COM5` (or `/dev/ttyACM0`) to the same compile command, or run `arduino-cli upload -b esp32:esp32:XIAO_ESP32S3 -p COM5 firmware/rear_unit` afterwards. If the port doesn't show up, hold BOOT while plugging in USB.

Monitor: `arduino-cli monitor -p COM5 -c baudrate=115200`.

What the two paths do:

- **`-I firmware/common`**: arduino-cli compiles a copy of the sketch in a temporary folder, so a relative `../common` include does not resolve there. `protocol.h` finds the shared header on the include path instead.
- **`-I firmware/rear_unit/build_config`**: the core's prebuilt `sdkconfig.h` limits NimBLE to 3 connections and enables periodic-advertising sync. With that setting, NimBLE-Arduino 2.5.x fails to compile on core 4.0.0 (`ble_hs_periodic_sync.c`). `build_config/sdkconfig.h` includes the real file, then raises the limit to 4 and turns periodic sync off. Without it the build stops with an `#error` that points here.

## Pairing

Each node exposes the Wingman service. Its role characteristic says which node it is. The rear unit remembers one address per role in flash (NVS namespace `wm_ble`).

- **First boot**, or any role with no remembered node: the unit scans for 15 s and keeps the strongest node of each missing role. Names (`Wingman-WL`, `-WR`, `-HM`, `-BAR`) come from the scan response, so scanning is active. Nodes are also matched on the service UUID.
- **Pairing mode:** hold both thumb buttons for 3 s, or type `p` on the serial console. The brake bar breathes amber during a 15 s scan, and the strongest advertising node of each role replaces the remembered one. Nodes that stay connected don't advertise, so they are kept. The bar buzzes `PAIRED` when the scan ends.
- **Forget everything:** type `f`. This also starts pairing mode.
- **Reconnect:** dropped nodes are reconnected automatically whenever they advertise again.
- **Link settings:** MTU 185 is requested. The connection interval is 15 ms for the bar and 30 ms for IMU nodes, with a 2 s supervision timeout. 2M PHY is requested.
- **Data:** IMU nodes only sample while subscribed, and the unit subscribes right after the role check.

Links are not encrypted or bonded in v1. Addresses are remembered, nothing more.

## Thumb buttons and sensor loss

**Buttons:**

- Press a side to start that side. Press the active side again to cancel. Press the other side to switch.
- A single press acts immediately. If the second button follows within 120 ms, the single action is undone and the press counts as "both":
  - released within 1 s: hazard on/off,
  - held 3 s: pairing mode.

**Model:**

- After any cancel, a side has to drop below p = 0.5 before the model can trigger it again. Without this, an arm still held out would re-fire the signal immediately.
- Gesture mode needs the bar and both wrists live (a packet within the last 1 s). The helmet is optional: it only lowers the threshold after a shoulder check.
- When a needed node goes quiet, the unit drops to buttons-only mode and buzzes `SENSOR_LOST` once. It returns to gesture mode by itself when the node is back.

## Logging (training data)

1. Format a microSD card FAT32 and create an empty file named `LOG_ENABLE` in its root.
2. Insert the card and power on.

Each boot writes a new file, `/WM_0001.CSV`, `/WM_0002.CSV`, and so on. It holds one row per 50 Hz frame and is flushed every second.

Columns:

- `t_ms`, `valid` (bits: 1 wrist L, 2 wrist R, 4 helmet, 8 bar, 16 frame IMU)
- buttons and grip flags, raw grip values
- both wrists' ax ay az (m/s²) and gx gy gz (°/s) in the node frame
- helmet yaw rate, head yaw relative to the bike, seconds since each shoulder check
- frame lean, yaw rate, longitudinal accel, heading
- the four smoothed model outputs
- `signal` (0 off, 1 left, 2 right, 3 hazard), `source` (1 thumb button, 2 gesture, 3 console), brake, gesture mode, battery voltage

Rows with `source = 1` are the rider's own labels.

The window runs 120 ms behind real time (`WM_WINDOW_DELAY_MS`), so the 10 Hz batches from the wrist nodes can be resampled to 50 Hz by nearest sample. Button presses bypass this delay.

## Power

- Battery thresholds:
  - below 3.45 V: warning haptic and tail pulse,
  - below 3.30 V: only the tail stays lit, and turn signals are tracked but not shown,
  - below 3.10 V for three readings in a row: deep sleep, waking every 10 min to re-check.
- A reading under 2.5 V means no cell (USB bench power), and the thresholds are ignored.
- **Idle sleep:** after 5 min with no frame motion and no rider input over BLE (button or grip change), the unit sleeps. It switches the 5 V rail off, arms the LSM6DSOX wake-up interrupt on INT1 (26 Hz low-power accel, 125 mg threshold), sets ext0 wake on GPIO4 and enters deep sleep. The wrist nodes' streams alone do not keep the unit awake.
- Serial `z` puts the unit to sleep right away.

## Serial console (115200)

State changes are printed as they happen: connections, signal on/off with the reason, brake, battery, sensor loss.

| Key | Action |
|---|---|
| `?` | status: signal, model output and features, battery, IMU, every node, logger |
| `l` / `r` | press the left / right thumb button |
| `b` | press both buttons briefly (hazard) |
| `p` | pairing mode |
| `f` | forget all nodes |
| `z` | sleep now |

## Not done yet (TODO)

- Trained int8 intent model (`WM_USE_TFLITE`, see `intent.cpp`).
- Over-the-air updates (the housing hides the USB port).
- BLE bonding / encryption.
- The node-side handling of `wm_config` (the rear unit writes version 1 at connect if the characteristic is writable).
- Every threshold needs checking on a real bike (bring-up tests 6–8).
