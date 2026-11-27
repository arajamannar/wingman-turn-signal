"""Generate the Wingman centre LED board: brake bar (8 LEDs) + tail strip (12 LEDs) on one T-shaped board.

Coordinates: origin = centre of the housing's lit face, x to the rider's right, KiCad y down
(so housing y = -KiCad y). Windows (from wingman_rear_unit.scad): brake bar 26 x 7 at y = -4,
tail strip 76 x 2.8 at y = +13.

Chain: J1 (IN, tail left end) -> D1..D6 tail left half -> D7..D14 brake bar -> D15..D20 tail right half -> J2 (OUT).

Run with KiCad's Python:
    "%LOCALAPPDATA%/Programs/KiCad/10.0/bin/python.exe" hardware/pcb/scripts/build_centre.py
"""
import json
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
import kicad_gen as kg  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
PCB_ROOT = os.path.normpath(os.path.join(HERE, ".."))
PROJ = "wingman_centre"
OUT = os.path.join(PCB_ROOT, "centre")
LIB = os.path.join(PCB_ROOT, "lib", "wingman.pretty")
os.makedirs(OUT, exist_ok=True)
SCH = os.path.join(OUT, PROJ + ".kicad_sch")
PCB = os.path.join(OUT, PROJ + ".kicad_pcb")

LED_SYM = "LED:WS2812B-2020"
LED_FP = "LED_SMD:LED_WS2812B-2020_PLCC4_2.0x2.0mm"
LED_NOSILK_NAME = "LED_WS2812B-2020_PLCC4_2.0x2.0mm_NoSilk"
LED_NOSILK = "wingman:" + LED_NOSILK_NAME
C0402 = "Capacitor_SMD:C_0402_1005Metric"
C0805 = "Capacitor_SMD:C_0805_2012Metric"
PADS_FP_NAME = "WirePads_1x03_P1.70mm_Drill0.5mm"
PADS_FP = "wingman:" + PADS_FP_NAME
CONN = "Connector_Generic:Conn_01x03"

TAIL_X = [-33 + 6 * i for i in range(12)]          # tail LEDs, 6 mm pitch, y = 13
BRAKE_X = [-11.2 + 3.2 * i for i in range(8)]      # brake LEDs, 3.2 mm pitch, y = -4
TAIL_Y, BRAKE_Y = 13.0, -4.0
chain = [("T", x) for x in TAIL_X[:6]] + [("B", x) for x in BRAKE_X] + [("T", x) for x in TAIL_X[6:]]
N = len(chain)

# ============================================================== schematic
sch = kg.Schematic(PROJ, "Wingman centre LED board", "0.1",
                   "Brake bar 8 + tail strip 12 x WS2812B-2020, one chain")
leds = []
for i in range(N):
    col, row = i % 10, i // 10
    at = (38.1 + col * 25.4, 63.5 + row * 38.1)
    ref = "D%d" % (i + 1)
    sch.symbol(LED_SYM, ref, "WS2812B-2020", at, LED_NOSILK if chain[i][0] == "B" else LED_FP)
    leds.append(at)
    sch.power("power:+5V", sch.pin_xy(LED_SYM, at, "4"))
    sch.power("power:GND", sch.pin_xy(LED_SYM, at, "2"))
for i in range(N - 1):
    a = sch.pin_xy(LED_SYM, leds[i], "1")
    b = sch.pin_xy(LED_SYM, leds[i + 1], "3")
    name = "D%d_D%d" % (i + 1, i + 2)
    if i % 10 != 9:
        sch.wire(a, b)
        sch.label(name, a)
    else:   # row break: connect by label
        sch.label(name, a)
        sch.label(name, b)
j1, j2 = (25.4, 152.4), (76.2, 152.4)
for ref, at, data in (("J1", j1, "DATA_IN"), ("J2", j2, "DATA_OUT")):
    sch.symbol(CONN, ref, "WirePads 5V/D/GND", at, PADS_FP)
    sch.power("power:+5V", sch.pin_xy(CONN, at, "1"))
    sch.power("power:GND", sch.pin_xy(CONN, at, "3"))
    sch.label(data, sch.pin_xy(CONN, at, "2"))
sch.label("DATA_IN", sch.pin_xy(LED_SYM, leds[0], "3"))
sch.label("DATA_OUT", sch.pin_xy(LED_SYM, leds[-1], "1"))
sch.power("power:PWR_FLAG", sch.pin_xy(CONN, j1, "1"))
sch.power("power:PWR_FLAG", sch.pin_xy(CONN, j1, "3"))
for ref, val, fp, at in (("C1", "10uF 10V X5R", C0805, (127.0, 152.4)), ("C2", "100nF 16V X7R", C0402, (152.4, 152.4))):
    sch.symbol("Device:C", ref, val, at, fp)
    sch.power("power:+5V", sch.pin_xy("Device:C", at, "1"))
    sch.power("power:GND", sch.pin_xy("Device:C", at, "2"))
sch.text("Chain: J1 (tail left end) -> D1..D6 tail left -> D7..D14 brake bar -> D15..D20 tail right -> J2.", (25.4, 175.26))
sch.text("C1/C2 decouple the whole board at the bridge; bottom layer is a solid GND plane.", (25.4, 180.34))
sch.save(SCH)
kg.write_wire_pads_fp(LIB, PADS_FP_NAME)
kg.write_nosilk_variant(LIB, "LED_SMD", "LED_WS2812B-2020_PLCC4_2.0x2.0mm", LED_NOSILK_NAME)
kg.write_fp_lib_table(OUT)
pro = os.path.join(OUT, PROJ + ".kicad_pro")
if not os.path.exists(pro):
    json.dump({"meta": {"filename": PROJ + ".kicad_pro", "version": 3}}, open(pro, "w"))
rc, out = kg.cli("sch", "erc", "--exit-code-violations", "-o", os.path.join(OUT, "erc.rpt"), SCH)
print("ERC:", "clean" if rc == 0 else "violations (see erc.rpt)")
nets = kg.netlist_nets(SCH, os.path.join(OUT, PROJ + ".net"))
sym_uuid = dict(sch.symbols)

# ============================================================== board
import pcbnew  # noqa: E402
from board_util import Board, led_local  # noqa: E402

bd = Board(PCB, nets, sym_uuid, LIB)
MM = pcbnew.FromMM
poly = Board.rect_poly(-15, -9.5, 15, 1.5)
poly.BooleanAdd(Board.rect_poly(-8, 1.0, 8, 10.5))
poly.BooleanAdd(Board.rect_poly(-40, 10, 40, 16))
poly.Simplify()
bd.outline_poly(poly)

ANG = 180     # chain runs toward +x: DIN/VSS on the upper side, VDD/DOUT on the lower side
for i, (row, x) in enumerate(chain):
    y = TAIL_Y if row == "T" else BRAKE_Y
    # brake bar at 3.2 mm pitch: LED outlines would overlap (and they face the diffuser anyway)
    bd.place(LED_NOSILK if row == "B" else LED_FP, "D%d" % (i + 1), "WS2812B-2020", x, y, ANG)

J1 = bd.place(PADS_FP, "J1", "WirePads 5V/D/GND", -37.2, 13.0, 0)      # pin1 +5V at x -38.9
J2 = bd.place(PADS_FP, "J2", "WirePads 5V/D/GND", 37.2, 13.0, 180)     # pin1 +5V at x +38.9
bd.place(C0805, "C1", "10uF 10V X5R", 2.4, 4.0, 0)
bd.place(C0402, "C2", "100nF 16V X7R", 2.0, 6.6, 0)

V5, GND = "+5V", "GND"
centre = {}
for i, (row, x) in enumerate(chain):
    ref = "D%d" % (i + 1)
    y = TAIL_Y if row == "T" else BRAKE_Y
    centre[ref] = (x, y)
    vdd = bd.pad(ref, 4)
    bd.track([vdd, (vdd[0], y + 1.6)], 0.4, V5)            # stub down to the rail
    vss = bd.pad(ref, 2)
    g = (vss[0], y - 1.55)
    bd.track([vss, g], 0.4, GND)
    bd.via(g, GND)

# 5 V rails below each row, joined by a vertical feed through the bridge
tail_rail_y, brake_rail_y = TAIL_Y + 1.6, BRAKE_Y + 1.6
p1, p1b = bd.pad("J1", 1), bd.pad("J2", 1)
bd.track([p1, (p1[0], tail_rail_y), (p1b[0], tail_rail_y), p1b], 0.5, V5)
bx0 = bd.pad("D7", 4)[0]
bx1 = bd.pad("D14", 4)[0]
bd.track([(bx0, brake_rail_y), (bx1, brake_rail_y)], 0.5, V5)
bd.track([(0.0, brake_rail_y), (0.0, tail_rail_y)], 0.5, V5)
c1a, c1b = bd.pad("C1", 1), bd.pad("C1", 2)
bd.track([c1a, (0.0, c1a[1])], 0.5, V5)
bd.track([c1b, (c1b[0] + 1.2, c1b[1])], 0.5, GND)
bd.via((c1b[0] + 1.2, c1b[1]), GND)
c2a, c2b = bd.pad("C2", 1), bd.pad("C2", 2)
bd.track([c2a, (0.0, c2a[1])], 0.3, V5)
bd.track([c2b, (c2b[0] + 0.9, c2b[1])], 0.3, GND)
bd.via((c2b[0] + 0.9, c2b[1]), GND)

# data chain
def din(ref):
    return bd.pad(ref, 3)


def dout(ref):
    return bd.pad(ref, 1)


def net_of(ref, pin):
    return bd.pad_net(ref, pin)


# J1 -> D1: up over the GND hole, then into DIN from above
j1d = bd.pad("J1", 2)
d = din("D1")
bd.track([j1d, (j1d[0], 11.6), (d[0], 11.6), d], 0.2, net_of("D1", 3))
for i in range(N - 1):
    a_ref, b_ref = "D%d" % (i + 1), "D%d" % (i + 2)
    o, n_ = dout(a_ref), din(b_ref)
    net = net_of(a_ref, 1)
    ra, rb = chain[i][0], chain[i + 1][0]
    if ra == rb:                       # same row: out right, diagonal up, into the next DIN
        xa, ya = centre[a_ref]
        xb, yb = centre[b_ref]
        bd.track([o, (xa + 1.515, ya + 0.55), (xb - 1.515, yb - 0.55), n_], 0.2, net)
    elif ra == "T":                    # tail D6 -> up the bridge (left) -> brake D7
        bd.track([o, (-1.2, o[1]), (-1.2, 10.55), (-6.0, 10.55), (-6.0, 0.8), (-13.6, 0.8),
                  (-13.6, n_[1]), n_], 0.2, net)
    else:                              # brake D14 -> down the bridge (right) -> tail D15
        bd.track([o, (13.6, o[1]), (13.6, 0.8), (6.0, 0.8), (6.0, 10.55), (n_[0], 10.55), n_], 0.2, net)
# D20 -> J2 pin 2: right, up over J2's GND hole, down into the pad
o = dout("D20")
j2d = bd.pad("J2", 2)
bd.track([o, (34.6, o[1]), (34.6, 11.6), (j2d[0], 11.6), j2d], 0.2, net_of("D20", 1))

bd.zone(GND, pcbnew.B_Cu)
bd.text("IN", -37.2, 15.3)
bd.text("OUT", 37.2, 15.3)
bd.text("WINGMAN CENTRE v0.1", 0, -7.6)
bd.save()
print("saved", PCB)
