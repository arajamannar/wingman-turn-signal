# Wingman turn signal

Gesture- and AI-driven turn signals for bicycles. Open hardware, v1.

Riders already signal a turn with their arm. Wingman notices that gesture, repeats it as amber chevrons on a seat-post light and as arrows projected onto the road, and switches off by itself when the turn is done. A small model on the bike decides what a raised arm means, so pointing at a pothole or fixing a helmet strap never sets it off.

> **Status: v1 design complete, not yet built.** Housing, enclosures, three PCBs and all firmware exist and pass their design checks (fit checks, KiCad ERC/DRC, clean compiles). Nothing has been assembled or measured yet, so currents, ride times and thresholds are estimates. Weatherproofing and break-proofing are planned for v2 in [issue #1](https://github.com/arajamannar/wingman-turn-signal/issues/1).

## What's here

| Path | What it is |
|---|---|
| [`poc/wingman-turn-signal.html`](poc/wingman-turn-signal.html) | Interactive 3D simulation: rider, junction turns, sensor streams, intent model, safety logic, plus the concept write-up |
| [`hardware/wingman-electronics.html`](hardware/wingman-electronics.html) | Electronics design: system map, wiring and pin map, fit check, power budget, BLE protocol, firmware tasks, bring-up tests |
| [`hardware/wingman_rear_unit.scad`](hardware/wingman_rear_unit.scad) | Rear-unit housing and seat-post back plate (OpenSCAD), STLs in [`hardware/out/`](hardware/out/) |
| [`hardware/wingman_internals.scad`](hardware/wingman_internals.scad), [`hardware/check_fit.sh`](hardware/check_fit.sh) | Every rear-unit part placed inside the housing; 73 collision, containment and light-path checks |
| [`hardware/pcb/`](hardware/pcb/) | KiCad 10 projects, generated from Python: chevron LED board (×6), centre LED board, carrier board, with Gerbers, BOM and pick-and-place in each `fab/` |
| [`hardware/wearables/`](hardware/wearables/) | Wrist pod, helmet clip and handlebar node enclosures (OpenSCAD, STLs, 197 fit checks) |
| [`firmware/common/wingman_protocol.h`](firmware/common/wingman_protocol.h) | BLE protocol shared by every board |
| [`firmware/rear_unit/`](firmware/rear_unit/) | Rear-unit firmware (XIAO ESP32S3 Sense): BLE central, IMU, intent model, safety logic, lights, logging, power |
| [`firmware/node/`](firmware/node/) | Sensor-node firmware (XIAO nRF52840 / Sense), one sketch built per role: left wrist, right wrist, helmet, handlebar |
| [`hardware/bom.csv`](hardware/bom.csv) | Bill of materials for all five nodes |

## How it works

- **Sensing:** capacitive grip pads and thumb buttons on the handlebar, motion-sensing wrist bands, a helmet clip that notices shoulder checks, and a motion sensor in the rear unit for lean, heading and braking.
- **Deciding:** the rear unit classifies each 2-second window as *none*, *left*, *right* or *other hand use*. v1 ships a hand-tuned stand-in with the same inputs and outputs as the planned int8 network; logged rides (microSD) are the training data for it.
- **Guarding:** plain logic around the model. A signal needs 250 ms above threshold, latches through the turn, and cancels itself after a 60° heading change once the bike is upright. The thumb button always overrides the model. The brake light runs from deceleration alone.
- **Showing:** 50 addressable LEDs (sequential amber chevrons, brake bar, tail strip), two gobo projectors that put arrows on the road, and a haptic tick on the handlebar.

## Build it

**Print:** rear-unit housing and back plate from `hardware/out/`, enclosures from `hardware/wearables/out/` (PETG or ASA; orientations are in each `.scad` header and in [`hardware/wearables/README.md`](hardware/wearables/README.md)).

**Order boards:** upload each `hardware/pcb/<board>/fab/wingman_<board>-gerbers.zip` (2 layers; chevron and centre 1.0 mm, carrier 1.6 mm). Check the AMC7135 pinout against its datasheet first (see [`hardware/pcb/README.md`](hardware/pcb/README.md)).

**Firmware** (Arduino CLI with the `esp32:esp32` and `Seeeduino:nrf52` cores):

```sh
# rear unit
arduino-cli compile -b esp32:esp32:XIAO_ESP32S3 \
  --build-property "compiler.c.extra_flags=-I<repo>/firmware/rear_unit/build_config" \
  --build-property "compiler.cpp.extra_flags=-I<repo>/firmware/rear_unit/build_config -I<repo>/firmware/common" \
  firmware/rear_unit

# sensor nodes: WM_ROLE 1 = left wrist, 2 = right wrist, 3 = helmet (Sense board), 4 = handlebar (plain board)
arduino-cli compile -b Seeeduino:nrf52:xiaonRF52840Sense --build-property "compiler.cpp.extra_flags=-DWM_ROLE=1" firmware/node
arduino-cli compile -b Seeeduino:nrf52:xiaonRF52840     --build-property "compiler.cpp.extra_flags=-DWM_ROLE=4" firmware/node
```

Details, libraries and flashing are in [`firmware/rear_unit/README.md`](firmware/rear_unit/README.md) and [`firmware/node/README.md`](firmware/node/README.md).

**Regenerate and check the design:**

```sh
bash hardware/check_fit.sh               # rear unit: 73 checks
bash hardware/wearables/check_fit.sh     # enclosures: 197 checks
bash hardware/pcb/scripts/build_all.sh   # all PCBs: ERC, DRC + parity, renders, fab files
```

## Road use

Rules for amber indicators and projected light on bicycles differ by country. The arm signal stays the legal signal in most places, which is why Wingman repeats it instead of replacing it. Addressable "amber" LEDs mix red and green and may not meet indicator colour requirements. Check local regulations before riding on public roads.

## Open work

**Before ordering and building v1**
- [#2](https://github.com/arajamannar/wingman-turn-signal/issues/2) Verify AMC7135 pinout and XIAO socket stack before ordering PCBs
- [#4](https://github.com/arajamannar/wingman-turn-signal/issues/4) Verify enclosure component sizes and first-print fit

**Bring-up on real hardware**
- [#3](https://github.com/arajamannar/wingman-turn-signal/issues/3) Run the nine bench tests
- [#5](https://github.com/arajamannar/wingman-turn-signal/issues/5) Verify IMU axis mapping
- [#6](https://github.com/arajamannar/wingman-turn-signal/issues/6) Measure currents, calibrate battery readings
- [#7](https://github.com/arajamannar/wingman-turn-signal/issues/7) Confirm BLE PHY/MTU/intervals, loss and latency
- [#10](https://github.com/arajamannar/wingman-turn-signal/issues/10) Tune grip pads and haptics
- [#11](https://github.com/arajamannar/wingman-turn-signal/issues/11) Tune rear-unit thresholds on a real bike

**Firmware features**
- [#8](https://github.com/arajamannar/wingman-turn-signal/issues/8) BLE bonding and encryption
- [#9](https://github.com/arajamannar/wingman-turn-signal/issues/9) Over-the-air updates
- [#12](https://github.com/arajamannar/wingman-turn-signal/issues/12) Collect labelled rides and train the int8 intent model
- [#14](https://github.com/arajamannar/wingman-turn-signal/issues/14) Build the offline training pipeline for the intent model

**Later revisions**
- [#13](https://github.com/arajamannar/wingman-turn-signal/issues/13) Rev B board candidates
- [#1](https://github.com/arajamannar/wingman-turn-signal/issues/1) v2: weatherproofing and break-proofing

## Contributing

Issues and pull requests are welcome, especially bench measurements, test results from real bikes, and labelled ride logs for training the model.

## Licence

- Hardware design files (`hardware/`: OpenSCAD, STLs, KiCad projects, BOM, electronics design): [CERN-OHL-P-2.0](LICENSE-HARDWARE)
- Software (`firmware/`, `poc/`, scripts): [MIT](LICENSE)
