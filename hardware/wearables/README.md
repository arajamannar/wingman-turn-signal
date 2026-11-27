# Wingman sensor-node enclosures, v1

Printable enclosures for the four Bluetooth sensor nodes: two wrist pods, one helmet clip and one handlebar node. Each enclosure is a single parametric OpenSCAD file. Units are millimetres.

v1 is functional and printable. It is **not weatherproof**: there are no gaskets, and the USB-C openings, LED window, cable notches and button holes are open. Weather sealing is planned for v2 and tracked in [GitHub issue #1](../../../../issues/1).

| File | Holds | Printed parts |
|---|---|---|
| `wingman_wrist_pod.scad` | Seeed XIAO nRF52840 Sense, 150 mAh LiPo | `base`, `lid` (x2 each: left and right pods are identical) |
| `wingman_helmet_clip.scad` | Seeed XIAO nRF52840 Sense, 150 mAh LiPo | `base`, plus one wrist-pod `lid` |
| `wingman_handlebar_node.scad` | XIAO nRF52840, MPR121 breakout, DRV2605L breakout, 10 mm coin motor, 300 mAh 502030 LiPo, two 6 mm IP67 tactile switches | `base`, `lid`, `cap` |
| `check_fit.sh` | Containment and collision check for all three | none |

Every file has a `part` selector: `base`, `lid` (and `cap` for the handlebar node) for printing; `assembly`, `fit` and, for the handlebar node, `section` for viewing; `check` and `outside` for the fit check. Ready-made STLs and preview images are in `out/`.

## Sizes

| Part | Size |
|---|---|
| Wrist pod body | 34.1 long (along the forearm) x 21.9 wide x 13.3 high; 31.1 wide across the strap slots, 32.3 across the spring-bar lugs |
| Helmet clip | 34.1 x 30.9 (body plus jaw) x 16.1 thick from the tongue to the lid |
| Handlebar node | 48.8 along the bar x 43.0 fore-aft; the lid is 18.0 above the top of the bar; 44.2 from the clamp bottom to the lid for a 22.2 mm bar (53.8 for 31.8 mm, where the clamp is 46.2 fore-aft) |

## Printing

Use PETG or ASA: PLA softens in a car or in summer sun. Print with 0.2 mm layers, 3 perimeters and 20-30 % infill. None of the parts needs supports.

| Part | Orientation on the bed |
|---|---|
| Wrist pod `base` | Floor down. The underside is rounded in 45-degree steps, and the strap slots are vertical. |
| Wrist pod and helmet `lid` | Top face down. The screw block stands up from the bed. |
| Helmet clip `base` | **Standing on its screw end** (the -X end face, the top when worn). The jaw and tongue are then vertical walls, so the tongue bends along its layers instead of across them. Use a brim; the part is 34 mm tall on a 22 x 31 mm footprint. |
| Handlebar node `base` | **On the clamp split face** (the flat face at the bar axis). The keel under the shell is 45 degrees or steeper, the bar bore has a flat bridge at the top, and the corner screw bosses have 45-degree undersides. |
| Handlebar node `lid` | Top face down. The switch sockets stand up from the bed. |
| Handlebar node `cap` | Split face down. The bore has a flat bridge at its lowest line. |

To print the oversize clamp, render with `-D bar_d=31.8`, or use the `_31.8` STLs. To use 20 mm spring bars on the wrist pod instead of strap slots, render with `-D 'strap="springbar"'`, or use `wrist_pod_base_springbar.stl`.

Fits use 0.25 mm of clearance per side. If your printer prints tight, raise `tol` by 0.05 and render again.

## Hardware

| Item | Wrist pod (each) | Helmet clip | Handlebar node |
|---|---|---|---|
| M2 x 6 countersunk screw (DIN 965 / ISO 7046), self-tapping into a 1.6 mm pilot | 2 | 2 | 4 |
| M3 x 12 socket head screw (ISO 4762) | | | 2 |
| M3 heat-set insert, about 4.6 OD x 5.7 long, into the 4.0 mm holes | | | 2 |
| 20 mm strap | hook-and-loop or NATO-style, through both slots; or a standard 20 mm watch strap on 20 mm spring bars (`springbar` base) | | |
| Double-sided foam tape, 0.3-0.4 mm | cell to XIAO underside | cell to XIAO underside | boards to floor, cell on top of the boards |
| Rubber strip, 0.5 mm (for example cut from an inner tube) | | | under the bar, in the `cap` only |
| Thin shielded cable, up to 3 mm OD | | | 2 (left and right grip foils) |

## Assembly

### Wrist pod and helmet clip

1. Solder the LiPo to the BAT+ and BAT- pads on the underside of the XIAO.
2. Lay the cell flat on the floor of the base, with its wires at the elbow end (away from the USB-C opening).
3. Put a 0.3 mm foam pad on the cell. Lower the XIAO component side up, with its USB-C receptacle into the end-wall opening. The receptacle face sits about 0.5 mm behind the outer surface.
4. Fit the lid: its screw block drops into the space above the cell at the end opposite the USB-C. Drive the two M2 x 6 countersunk screws through the end wall into the block.
5. Check that the onboard LED shows through the slot in the lid and that a USB-C cable seats fully.

### Handlebar node

1. Press the two M3 heat-set inserts into the split face of the base.
2. Stick the coin motor into the floor pocket, face down, using its own adhesive. Run its leads along the groove toward the DRV2605L.
3. Lay the boards on the floor with foam tape: DRV2605L at the rear outboard corner, MPR121 at the front outboard corner, XIAO at the rear inboard corner with USB-C in the rear-wall opening. The corner screw bosses overhang the board corners, so lower each board next to its corner and slide it in underneath. Fit the XIAO last by sliding it rearward into the USB-C opening.
4. Push the two switches into the lid sockets from below, plunger first, and fix them with a drop of CA glue. The outboard button is the left-turn button and the inboard button is the right-turn button; the arrows on the lid match.
5. Route the grip cables through the notches at the top of the end walls: the left cable leaves at the outboard end, the right cable at the inboard end. Tie a knot or fit a small cable tie inside each wall as strain relief.
6. Put the cell on foam tape on top of the boards, then screw the lid down with four M2 x 6.
7. Put the rubber strip in the cap. Fit the node on the bar inboard of the left grip, buttons toward the rider, and tighten the two M3 x 12 screws evenly from below. The upper half sits directly on the bar, so the motor vibration reaches the bar through 1.6 mm of plastic.

## Wearing orientation (the firmware depends on it)

| Node | Orientation |
|---|---|
| Wrist pods (left and right) | On the back of the wrist, lid (LED window) away from the skin, USB-C toward the fingers. The arrow on the lid points toward the fingers. Both pods are worn the same way, so on each hand the board sits in the same place relative to the hand. |
| Helmet clip | On the **left** helmet strap, lid (LED window) facing outward away from the cheek, USB-C pointing **down** toward the chin buckle. The lid arrow points down. The jaw opens toward the back of the head: slide the strap in from behind. |
| Handlebar node | On top of the bar inboard of the left grip, lid up, USB-C facing the rider. XIAO axes: long edge fore-aft, component side up. |

Model axes, if you need them for the firmware: in the wrist-pod file +X points toward the fingers and +Z away from the skin. In the helmet file +X points down, +Z points outward from the head and +Y points to the rear. In the handlebar file +X runs along the bar toward the stem, +Y points forward and +Z points up. The XIAO sits with its USB-C toward +X in the pods and toward -Y on the handlebar.

## Fit check

```
bash hardware/wearables/check_fit.sh
```

This uses the same method as `hardware/check_fit.sh`. Each component is a conservative envelope module. `part="outside"` renders a component minus the cavity, and `part="check"` renders the intersection of two items. OpenSCAD's "top level object is empty" message counts as a pass. The script checks every component against the cavity and every pair of shells and components against each other. Screws are allowed to cut into their own pilot holes. The script runs the wrist pod in both strap variants and the handlebar node for both bar sizes.

## Assumed component sizes: verify against real parts

| Component | Envelope used | Note |
|---|---|---|
| XIAO nRF52840 (Sense) | 21.0 x 17.8 x 4.5 overall, 1.2 mm PCB, USB-C 9.0 wide x 3.3 high overhanging the edge by 1.0 | Check the overhang and the LED positions. The lid window spans 14 mm across both sides of the receptacle, 2.6 mm in from the USB edge. |
| 150 mAh LiPo | 30 x 17 x 4.5 with protection board and wires | Cells sold as "150 mAh" vary; anything up to this envelope fits. |
| 300 mAh 502030 LiPo | 31 x 21 x 5.5 | A 502030 with its protection board can be 33-35 mm long. Measure yours; the node has about 6 mm of spare length toward the inboard end. |
| MPR121 breakout (Adafruit 1982) | 26 x 20 x 4 | Adafruit does not publish a size for this board, so this is the conservative envelope. Measure the board with its wires soldered. |
| DRV2605L breakout (Adafruit 2305) | 26 x 18 x 4.6 | From the Adafruit product page (25.8 x 17.8 x 4.6). This is larger than the 18 x 13 x 3 first assumed, and the layout is sized for it. |
| 10 mm coin motor | 10 x 3.0 | Adafruit 1201 is 10 x 2.7. |
| 6 mm IP67 tactile switch | 6 x 6 body x 3.5, 3.5 mm plunger 1.5 high (5.0 overall), 7.6 x 6.6 x 2.5 for the legs and wires | The plunger stands 0.5 mm above the lid only if the overall height is 5.0 mm. For other heights, change `sw_plunger_h` and `sw_pocket`. |
| Helmet webbing | 15-25 mm wide, 1-2 mm thick | The jaw rests at a 0.8 mm gap and opens up to about 1.6 mm without overstraining PETG. |

Also check on the first print:

- the USB-C plug seats fully in both pod types and in the node (the overmould relief is 11.5 x 6.5 mm);
- the M2 screws bite in the 1.6 mm pilots (use 1.5 mm if your printer prints holes large);
- the helmet jaw grips your strap without sliding: the clamping force is about 4 N on 1.5 mm webbing;
- the clamp grips the bar without rotating, with the rubber strip fitted.
