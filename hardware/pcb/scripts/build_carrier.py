"""Generate the Wingman rear-unit carrier board (60 x 18 mm, 2 layers).

Holds the XIAO ESP32S3 Sense on 2 x 7 pin sockets, the 74AHCT1G125 pixel level shifter, two AMC7135
projector drivers, the battery divider, the boost EN pull-down, decoupling, and wire pads to the cell,
the XIAO's battery pads, the 5 V step-up module, the pixel chain, the projectors and the IMU breakout.

Board frame: KiCad x/y with origin at the board centre. In the housing the board sits on the back plate
in the upper half: housing x = board x - 4, housing y = 10.6 - board y, component side toward the lit face.

Routing plan: every signal leaves the XIAO's lower pin row on its own horizontal lane (ordered so no
lanes cross); battery and 5 V run on the bottom layer; both layers are otherwise GND pours.

Run with KiCad's Python:
    "%LOCALAPPDATA%/Programs/KiCad/10.0/bin/python.exe" hardware/pcb/scripts/build_carrier.py
"""
import json
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
import kicad_gen as kg  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
PCB_ROOT = os.path.normpath(os.path.join(HERE, ".."))
PROJ = "wingman_carrier"
OUT = os.path.join(PCB_ROOT, "carrier")
LIB = os.path.join(PCB_ROOT, "lib", "wingman.pretty")
os.makedirs(OUT, exist_ok=True)
SCH = os.path.join(OUT, PROJ + ".kicad_sch")
PCB = os.path.join(OUT, PROJ + ".kicad_pcb")

XIAO_FP = "wingman:Seeed_XIAO_THT_2x7_P2.54mm"
SOT89 = "Package_TO_SOT_SMD:SOT-89-3"
SOT235 = "Package_TO_SOT_SMD:SOT-23-5"
R0402 = "Resistor_SMD:R_0402_1005Metric"
C0402 = "Capacitor_SMD:C_0402_1005Metric"
C0805 = "Capacitor_SMD:C_0805_2012Metric"
C1210 = "Capacitor_SMD:C_1210_3225Metric"
HOLE = "MountingHole:MountingHole_2.2mm_M2"


def pads_fp(n):
    return "wingman:WirePads_1x%02d_P1.70mm_Drill0.5mm" % n


POWER = {"+BATT": "power:+BATT", "GND": "power:GND", "+5V": "power:+5V", "+3V3": "power:+3V3"}

# ref: (lib_id, value, footprint, {pin: net})
PARTS = {
    "U1": ("wingman:XIAO_ESP32S3", "XIAO ESP32S3 Sense", XIAO_FP,
           {"1": "VBAT_SENSE", "2": "PWM_PROJ_L", "3": "PWM_PROJ_R", "4": "IMU_INT1", "5": "SDA", "6": "SCL",
            "7": "PIX_3V3", "8": "BOOST_EN", "9": "NC", "10": "NC", "11": "NC", "12": "+3V3", "13": "GND", "14": "NC"}),
    "U2": ("74xGxx:74LVC1G125", "74AHCT1G125", SOT235,
           {"1": "GND", "2": "PIX_3V3", "3": "GND", "4": "PIX_5V", "5": "+5V"}),
    "U3": ("wingman:AMC7135", "AMC7135", SOT89, {"1": "PROJ_R_K", "2": "GND", "3": "PWM_PROJ_R"}),
    "U4": ("wingman:AMC7135", "AMC7135", SOT89, {"1": "PROJ_L_K", "2": "GND", "3": "PWM_PROJ_L"}),
    "R1": ("Device:R", "100k", R0402, {"1": "VBAT_SENSE", "2": "+BATT"}),
    "R2": ("Device:R", "100k", R0402, {"1": "VBAT_SENSE", "2": "GND"}),
    "R3": ("Device:R", "100k", R0402, {"1": "GND", "2": "BOOST_EN"}),
    "R4": ("Device:R", "330", R0402, {"1": "PIX_5V", "2": "PIX_DOUT"}),
    "C1": ("Device:C", "100nF 16V X7R", C0402, {"1": "+5V", "2": "GND"}),
    "C2": ("Device:C", "47uF 10V X5R", C1210, {"1": "+5V", "2": "GND"}),
    "C3": ("Device:C", "47uF 10V X5R", C1210, {"1": "+5V", "2": "GND"}),
    "C4": ("Device:C", "10uF 10V X5R", C0805, {"1": "+BATT", "2": "GND"}),
    "J1": ("Connector_Generic:Conn_01x02", "BAT in (+, -)", pads_fp(2), {"1": "+BATT", "2": "GND"}),
    "J2": ("Connector_Generic:Conn_01x02", "XIAO BAT pads (+, -)", pads_fp(2), {"1": "+BATT", "2": "GND"}),
    "J3": ("Connector_Generic:Conn_01x04", "5V step-up (VIN, GND, EN, VOUT)", pads_fp(4),
           {"1": "+BATT", "2": "GND", "3": "BOOST_EN", "4": "+5V"}),
    "J4": ("Connector_Generic:Conn_01x03", "Pixel chain (5V, DIN, GND)", pads_fp(3), {"1": "+5V", "2": "PIX_DOUT", "3": "GND"}),
    "J5": ("Connector_Generic:Conn_01x02", "Projector R (LED+, LED-)", pads_fp(2), {"1": "+BATT", "2": "PROJ_R_K"}),
    "J6": ("Connector_Generic:Conn_01x02", "Projector L (LED+, LED-)", pads_fp(2), {"1": "+BATT", "2": "PROJ_L_K"}),
    "J7": ("Connector_Generic:Conn_01x03", "IMU breakout (INT1, SDA, SCL)", pads_fp(3),
           {"1": "IMU_INT1", "2": "SDA", "3": "SCL"}),
    "J8": ("Connector_Generic:Conn_01x02", "IMU breakout power (3V3, GND)", pads_fp(2), {"1": "+3V3", "2": "GND"}),
    "H1": ("Mechanical:MountingHole", "M2", HOLE, {}),
    "H2": ("Mechanical:MountingHole", "M2", HOLE, {}),
}

# project symbols must exist before the schematic embeds them
import subprocess  # noqa: E402
subprocess.run([sys.executable, os.path.join(HERE, "make_symbols.py")], check=True, capture_output=True)

# ============================================================== schematic
sch = kg.Schematic(PROJ, "Wingman rear-unit carrier board", "0.1",
                   "XIAO ESP32S3 Sense, pixel level shifter, projector drivers, battery sense, wire pads")
order = ["U1", "U2", "U3", "U4", "R1", "R2", "R3", "R4", "C1", "C2", "C3", "C4",
         "J1", "J2", "J3", "J4", "J5", "J6", "J7", "J8", "H1", "H2"]
pos = {}
for i, ref in enumerate(order):
    col, row = i % 6, i // 6
    pos[ref] = (38.1 + col * 40.64, 50.8 + row * 40.64)
for ref in order:
    lib_id, val, fp, pins = PARTS[ref]
    at = pos[ref]
    sch.symbol(lib_id, ref, val, at, fp)
    for num, net in pins.items():
        p = sch.pin_xy(lib_id, at, num)
        if net == "NC":
            sch.no_connect(p)
        elif net in POWER:
            sch.power(POWER[net], p)
        else:
            sch.label(net, p)
sch.power("power:PWR_FLAG", sch.pin_xy("Connector_Generic:Conn_01x02", pos["J1"], "1"))
sch.power("power:PWR_FLAG", sch.pin_xy("Connector_Generic:Conn_01x02", pos["J1"], "2"))
sch.power("power:PWR_FLAG", sch.pin_xy("Connector_Generic:Conn_01x04", pos["J3"], "4"))
notes = [
    "XIAO pins: D0 battery sense, D1/D2 projector PWM into AMC7135 VDD, D3 IMU INT1 (deep-sleep wake), D4/D5 I2C,",
    "D6 (GPIO43) pixel data via 74AHCT1G125, D7 (GPIO44) step-up EN with R3 pull-down. D8-D10 are used by the Sense microSD.",
    "J2 goes to the BAT+/BAT- pads on the XIAO's underside. The IMU breakout (LSM6DSOX, with its own pull-ups) wires to J7/J8.",
    "AMC7135 pinout (1 OUT, 2 GND/tab, 3 VDD) is from secondary sources: verify against the ADDtek datasheet before ordering.",
]
for i, t in enumerate(notes):
    sch.text(t, (25.4, 200.66 + 5.08 * i))
sch.save(SCH)

kg.write_xiao_fp(LIB)
for n in (2, 3, 4):
    kg.write_wire_pads_fp(LIB, "WirePads_1x%02d_P1.70mm_Drill0.5mm" % n, n=n)
kg.write_fp_lib_table(OUT)
kg.write_sym_lib_table(OUT)
pro = os.path.join(OUT, PROJ + ".kicad_pro")
if not os.path.exists(pro):
    json.dump({"meta": {"filename": PROJ + ".kicad_pro", "version": 3}}, open(pro, "w"))
rc, out = kg.cli("sch", "erc", "--exit-code-violations", "-o", os.path.join(OUT, "erc.rpt"), SCH)
print("ERC:", "clean" if rc == 0 else "violations (see erc.rpt)")
nets = kg.netlist_nets(SCH, os.path.join(OUT, PROJ + ".net"))
print("nets:", ", ".join(sorted(nets)))
sym_uuid = dict(sch.symbols)

# ============================================================== board
import pcbnew  # noqa: E402
from board_util import Board  # noqa: E402

bd = Board(PCB, nets, sym_uuid, LIB, thickness=1.6)
poly = Board.rect_poly(-30, -9, 30, 9)
bd.outline_poly(poly)


def N(name):
    """Net name as KiCad exported it (local labels get a '/' prefix)."""
    return name if name in nets else "/" + name


placement = {
    "U1": (-18.5, 0, 0), "U2": (9.6, 2.6, 0), "U3": (19.5, 3.0, 270), "U4": (25.5, 3.0, 270),
    "R1": (-1.5, -5.0, 0), "R2": (-1.5, -4.0, 0), "R3": (8.0, -4.4, 90), "R4": (12.6, 3.55, 0),
    "C1": (12.6, 1.65, 0), "C2": (14.0, -6.9, 0), "C3": (19.5, -6.9, 0), "C4": (14.8, 5.8, 0),
    "J1": (0.25, -8.0, 0), "J2": (-3.75, -8.0, 0), "J3": (7.15, -8.0, 0), "J4": (28.8, -2.3, 270),
    "J5": (20.85, 8.0, 0), "J6": (25.85, 8.0, 0), "J7": (-5.0, 1.3, 270), "J8": (-3.3, 1.45, 270),
    "H1": (-2.0, 6.6, 0), "H2": (25.5, -7.2, 0),
}
for ref, (x, y, a) in placement.items():
    lib_id, val, fp, _ = PARTS[ref]
    bd.place(fp, ref, val, x, y, a)

P = bd.pad
T, B = pcbnew.F_Cu, pcbnew.B_Cu

# sanity checks on the footprints whose geometry the routing depends on
def near(a, b, tol=0.05):
    return abs(a[0] - b[0]) < tol and abs(a[1] - b[1]) < tol


assert near(P("U1", 1), (-26.12, 7.62)) and near(P("U1", 8), (-10.88, -7.62)) and near(P("U1", 12), (-21.04, -7.62))
assert near(P("U3", 3), (18.0, 1.05)) and near(P("U3", 1), (21.0, 1.05)), (P("U3", 3), P("U3", 1))
assert near(P("U2", 2), (8.4625, 2.6)) and near(P("U2", 5), (10.7375, 1.65))
assert near(P("R3", 2), (8.0, -4.91)), P("R3", 2)
assert near(P("J7", 1), (-5.0, -0.4)) and near(P("J4", 1), (28.8, -4.0)), (P("J7", 1), P("J4", 1))
assert near(P("J8", 1), (-3.3, 0.6)), P("J8", 1)

SIG, PWR = 0.25, 0.5
# --- signal lanes from the XIAO's lower row (top layer)
bd.track([P("U1", 1), (-26.12, -4.0), P("R2", 1)], SIG, N("VBAT_SENSE"))
bd.track([P("R1", 1), P("R2", 1)], SIG, N("VBAT_SENSE"))
bd.track([P("U1", 2), (-23.58, -2.8), (24.0, -2.8), P("U4", 3)], SIG, N("PWM_PROJ_L"))
bd.track([P("U1", 3), (-21.04, -1.6), (18.0, -1.6), P("U3", 3)], SIG, N("PWM_PROJ_R"))
bd.track([P("U1", 4), (-18.5, -0.4), P("J7", 1)], SIG, N("IMU_INT1"))
bd.track([P("U1", 5), (-15.96, 1.3), P("J7", 2)], SIG, N("SDA"))
bd.track([P("U1", 6), (-13.42, 3.0), P("J7", 3)], SIG, N("SCL"))
bd.track([P("U1", 7), (-10.88, 4.7), (7.4, 4.7), (7.4, 2.6), P("U2", 2)], SIG, N("PIX_3V3"))
# --- upper row
bd.track([P("U1", 8), (-10.88, -5.8), (8.0, -5.8), P("J3", 3)], SIG, N("BOOST_EN"))
bd.track([(8.0, -5.8), P("R3", 2)], SIG, N("BOOST_EN"))
bd.track([P("U1", 12), (-21.04, -6.2), (-3.3, -6.2), P("J8", 1)], SIG, "+3V3", B)

# --- battery (bottom layer)
bd.track([P("J2", 1), (-4.6, -6.8), (4.6, -6.8), P("J3", 1)], PWR, "+BATT", B)
bd.track([P("J1", 1), (-0.6, -6.8)], PWR, "+BATT", B)
bd.track([P("R1", 2), (-0.2, -5.0)], SIG, "+BATT")
bd.via((-0.2, -5.0), "+BATT")
bd.track([(-0.2, -5.0), (-0.2, -6.8)], SIG, "+BATT", B)
bd.track([(3.0, -6.8), (3.0, 6.6), (25.0, 6.6), P("J6", 1)], PWR, "+BATT", B)
bd.track([(20.0, 6.6), P("J5", 1)], PWR, "+BATT", B)
bd.track([P("C4", 1), (12.7, 6.6)], 0.4, "+BATT")
bd.via((12.7, 6.6), "+BATT")

# --- 5 V (bottom layer)
bd.track([P("J3", 4), (9.7, -4.6), (28.8, -4.6), P("J4", 1)], PWR, "+5V", B)
bd.track([(10.74, -4.6), (10.74, 0.5)], 0.4, "+5V", B)
bd.via((10.74, 0.5), "+5V")
bd.track([(10.74, 0.5), P("U2", 5)], 0.4, "+5V")
bd.track([P("U2", 5), P("C1", 1)], 0.3, "+5V")
for c in ("C2", "C3"):
    p = P(c, 1)
    bd.track([p, (p[0], -4.6)], PWR, "+5V")
    bd.via((p[0], -4.6), "+5V")

# --- pixel data: U2 Y -> R4 -> bottom -> J4 pin 2
bd.track([P("U2", 4), P("R4", 1)], SIG, N("PIX_5V"))
bd.track([P("R4", 2), (14.0, 3.55)], SIG, N("PIX_DOUT"))
bd.via((14.0, 3.55), N("PIX_DOUT"))
bd.track([(14.0, 3.55), (27.0, 3.55), (27.0, -2.3), P("J4", 2)], SIG, N("PIX_DOUT"), B)

# --- projector cathodes (top layer, 350 mA)
bd.track([P("U3", 1), (22.4, 1.05), (22.4, 7.0), P("J5", 2)], 0.6, N("PROJ_R_K"))
bd.track([P("U4", 1), (27.9, 1.05), (27.9, 7.0), P("J6", 2)], 0.6, N("PROJ_L_K"))

# --- GND pours on both layers, stitched
bd.zone("GND", T)
bd.zone("GND", B)
for xy in ((-6.0, 6.5), (5.0, 2.0), (16.5, 0.0), (23.0, -5.5), (-8.0, -3.4), (1.0, 7.8), (17.0, 7.8)):
    bd.via(xy, "GND")

# --- labels on the back, where the wires are soldered
for txt, x, y in (("BAT", 0.25, -6.2), ("XBAT", -3.75, -6.2), ("STEP-UP", 7.15, -6.4), ("3V3 G", -2.0, 1.45),
                  ("PIX", 26.8, -5.6), ("PROJ R", 20.85, 6.0), ("PROJ L", 25.85, 6.0), ("IMU", -6.9, 1.3)):
    bd.text(txt, x, y, size=0.8, angle=90 if txt in ("IMU", "3V3 G") else 0)
bd.text("WINGMAN CARRIER v0.1", 14.0, -1.4, size=0.8)
bd.save()
print("saved", PCB)
