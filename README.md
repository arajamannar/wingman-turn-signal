# Wingman turn signal

Gesture- and AI-driven turn signals for bicycles. Open hardware proof of concept.

Riders already signal a turn with their arm. Wingman notices that gesture, repeats it as amber chevrons on a seat-post light and as arrows projected onto the road, and switches off by itself when the turn is done. A small model on the bike decides what a raised arm means, so pointing at a pothole or fixing a helmet strap never sets it off.

> **Status:** proof of concept. The design, simulation and fit checks are done. Nothing has been built or measured yet, so currents and ride times are estimates.

## What's here

| Path | What it is |
|---|---|
| [`poc/wingman-turn-signal.html`](poc/wingman-turn-signal.html) | Interactive 3D simulation: rider, junction turns, sensor streams, intent model, safety logic, plus the concept write-up |
| [`hardware/wingman-electronics.html`](hardware/wingman-electronics.html) | Electronics design: system map, rear-unit wiring and pin map, power budget, BLE protocol, firmware tasks, bring-up tests |
| [`hardware/wingman_rear_unit.scad`](hardware/wingman_rear_unit.scad) | Parametric OpenSCAD model of the rear-unit housing and seat-post back plate |
| [`hardware/out/`](hardware/out/) | Printable `housing.stl` and `backplate.stl`, plus preview renders |
| [`hardware/wingman_internals.scad`](hardware/wingman_internals.scad) | Electronics placed inside the housing, for the fit check |
| [`hardware/check_fit.sh`](hardware/check_fit.sh) | Runs 61 OpenSCAD collision, containment and light-path checks |
| [`hardware/bom.csv`](hardware/bom.csv) | Bill of materials for all five boards |

## How it works

- **Sensing:** capacitive grip pads and thumb buttons on the handlebar, motion-sensing wrist bands, a helmet clip that notices shoulder checks, and a motion sensor in the rear unit for lean, heading and braking.
- **Deciding:** a small temporal CNN (int8, about 20 KB) on the rear unit's ESP32-S3 classifies each 2-second window as *none*, *left*, *right* or *other hand use*.
- **Guarding:** plain logic around the model. A signal needs 250 ms above threshold, latches through the turn, and cancels itself after a 60° heading change once the bike is upright. The thumb button always overrides the model. The brake light runs from deceleration alone.
- **Showing:** sequential amber chevrons, two gobo projectors that put arrows on the road, a brake bar, and a haptic tick on the handlebar.

## View the pages

Open either HTML file in a browser. The simulation loads three.js from a CDN, so it needs an internet connection.

## Hardware

Print the housing in PETG or ASA with the lit face down. The back plate fits a 27.2 mm seat post leaning back 17° by default; change `post_d` and `post_tilt` for other bikes.

Rebuild the STLs with [OpenSCAD](https://openscad.org/):

```sh
openscad -o hardware/out/housing.stl   -D 'part="housing"'   hardware/wingman_rear_unit.scad
openscad -o hardware/out/backplate.stl -D 'part="backplate"' hardware/wingman_rear_unit.scad
```

After changing the housing or any part outline, run the fit check:

```sh
bash hardware/check_fit.sh
```

## Road use

Rules for amber indicators and projected light on bicycles differ by country. The arm signal stays the legal signal in most places, which is why Wingman repeats it instead of replacing it. Addressable "amber" LEDs mix red and green and may not meet indicator colour requirements. Check local regulations before riding on public roads.

## Contributing

Issues and pull requests are welcome, especially bench measurements, firmware, and test results from real bikes.

## Licence

- Hardware design files (`hardware/*.scad`, STLs, BOM, electronics design): [CERN-OHL-P-2.0](LICENSE-HARDWARE)
- Software and web pages (`poc/`, scripts): [MIT](LICENSE)
