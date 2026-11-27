"""Generate the Wingman chevron LED board: schematic, netlist-driven PCB, checks.

One design serves all six chevrons: rotate it 180 degrees in-plane to turn "<" into ">".
Geometry matches hardware/wingman_rear_unit.scad (chev_s = 8, chev_t = 4, board = window + 1.0 mm).

Run with KiCad's Python:
    "%LOCALAPPDATA%/Programs/KiCad/10.0/bin/python.exe" hardware/pcb/scripts/build_chevron.py
"""
import json
import math
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
import kicad_gen as kg  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
PCB_ROOT = os.path.normpath(os.path.join(HERE, ".."))
PROJ = "wingman_chevron"
OUT = os.path.join(PCB_ROOT, "chevron")
LIB = os.path.join(PCB_ROOT, "lib", "wingman.pretty")
os.makedirs(OUT, exist_ok=True)
os.makedirs(LIB, exist_ok=True)
SCH = os.path.join(OUT, PROJ + ".kicad_sch")
PCB = os.path.join(OUT, PROJ + ".kicad_pcb")

N_LED = 5
LED_FP = "LED_SMD:LED_WS2812B-2020_PLCC4_2.0x2.0mm"
CAP_FP = "Capacitor_SMD:C_0402_1005Metric"
PADS_FP_NAME = "WirePads_1x03_P1.70mm_Drill0.5mm"
PADS_FP = "wingman:" + PADS_FP_NAME

# ============================================================== schematic
sch = kg.Schematic(PROJ, "Wingman chevron LED board", "0.1",
                   "5 x WS2812B-2020 in a chevron, wire pads at both arm ends")
G = 1.27
Y = 76.2
x0 = 63.5
pitch = 25.4
leds = []
for i in range(N_LED):
    at = (x0 + i * pitch, Y)
    ref = "D%d" % (i + 1)
    sch.symbol("LED:WS2812B-2020", ref, "WS2812B-2020", at, LED_FP)
    leds.append((ref, at))
    sch.power("power:+5V", sch.pin_xy("LED:WS2812B-2020", at, "4"))
    sch.power("power:GND", sch.pin_xy("LED:WS2812B-2020", at, "2"))
for i in range(N_LED - 1):
    a = sch.pin_xy("LED:WS2812B-2020", leds[i][1], "1")
    b = sch.pin_xy("LED:WS2812B-2020", leds[i + 1][1], "3")
    sch.wire(a, b)
    sch.label("D%d_D%d" % (i + 1, i + 2), a)

# input connector J1, output connector J2 (pin 1 = +5V, 2 = data, 3 = GND)
for ref, at, data, lbl_pin in (("J1", (30.48, Y), "DATA_IN", None), ("J2", (x0 + (N_LED - 1) * pitch + 30.48, Y), "DATA_OUT", None)):
    sch.symbol("Connector_Generic:Conn_01x03", ref, "WirePads 5V/D/GND" if ref == "J1" else "WirePads 5V/D/GND",
               at, PADS_FP)
    p1 = sch.pin_xy("Connector_Generic:Conn_01x03", at, "1")
    p2 = sch.pin_xy("Connector_Generic:Conn_01x03", at, "2")
    p3 = sch.pin_xy("Connector_Generic:Conn_01x03", at, "3")
    sch.power("power:+5V", p1)
    sch.power("power:GND", p3)
    sch.label(data, p2)
sch.label("DATA_IN", sch.pin_xy("LED:WS2812B-2020", leds[0][1], "3"))
sch.label("DATA_OUT", sch.pin_xy("LED:WS2812B-2020", leds[-1][1], "1"))
# power flags on the input connector
j1 = (30.48, Y)
sch.power("power:PWR_FLAG", sch.pin_xy("Connector_Generic:Conn_01x03", j1, "1"))
sch.power("power:PWR_FLAG", sch.pin_xy("Connector_Generic:Conn_01x03", j1, "3"))
sch.text("Chain: J1 (upper arm end) -> D1..D5 (D3 at the tip) -> J2 (lower arm end).", (25.4, 127))
sch.text("Rotate the board 180 deg for right-hand chevrons. Bottom layer is a solid GND plane.", (25.4, 132.08))
sch.text("No per-pixel capacitors: the 4.8 mm arms have no room. Decoupling (10 uF + 100 nF) sits on the", (25.4, 137.16))
sch.text("boards that feed each chain segment; the GND plane and 0.4-0.5 mm 5 V rail keep the loop short.", (25.4, 142.24))
sch.save(SCH)
kg.write_wire_pads_fp(LIB, PADS_FP_NAME)
kg.write_fp_lib_table(OUT)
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

MM = pcbnew.FromMM


def V(x, y):
    return pcbnew.VECTOR2I(MM(x), MM(y))


board = pcbnew.NewBoard(PCB)
board.SetCopperLayerCount(2)
ds = board.GetDesignSettings()
ds.SetBoardThickness(MM(1.0))
ds.m_MinClearance = MM(0.15)
ds.m_TrackMinWidth = MM(0.15)
ds.m_ViasMinSize = MM(0.5)
ds.m_MinThroughDrill = MM(0.3)
ds.m_CopperEdgeClearance = MM(0.3)
ds.m_HoleClearance = MM(0.25)
netclass = ds.m_NetSettings.GetDefaultNetclass()
netclass.SetClearance(MM(0.15))
netclass.SetTrackWidth(MM(0.2))
netclass.SetViaDiameter(MM(0.6))
netclass.SetViaDrill(MM(0.3))

# --- outline: chevron window inflated by 1.0 mm
WIN = [(-8, 0), (0, -8), (4, -8), (-4, 0), (4, 8), (0, 8)]
poly = pcbnew.SHAPE_POLY_SET()
poly.NewOutline()
for x, y in WIN:
    poly.Append(MM(x), MM(y))
poly.Inflate(MM(1.0), pcbnew.CORNER_STRATEGY_ROUND_ALL_CORNERS, MM(0.005))
edge = pcbnew.PCB_SHAPE(board, pcbnew.SHAPE_T_POLY)
edge.SetPolyShape(poly)
edge.SetLayer(pcbnew.Edge_Cuts)
edge.SetFilled(False)
edge.SetWidth(MM(0.05))
board.Add(edge)

# --- nets from the schematic netlist
netinfo = {}
for name in nets:
    ni = pcbnew.NETINFO_ITEM(board, name)
    board.Add(ni)
    netinfo[name] = ni
pin_net = {(r, p): n for n, nodes in nets.items() for r, p in nodes}


def place(fpid, ref, value, x, y, angle):
    lib, name = fpid.split(":")
    libpath = LIB if lib == "wingman" else os.path.join(kg.FP_DIR, lib + ".pretty")
    m = pcbnew.FootprintLoad(libpath, name)
    m.SetFPID(pcbnew.LIB_ID(lib, name))
    m.SetReference(ref)
    m.SetValue(value)
    m.SetPath(pcbnew.KIID_PATH("/" + sym_uuid[ref]))
    m.SetPosition(V(x, y))
    m.SetOrientationDegrees(angle)
    board.Add(m)
    for pad in m.Pads():
        n = pin_net.get((ref, pad.GetNumber()))
        if n:
            pad.SetNet(netinfo[n])
    m.Reference().SetVisible(False)
    m.Value().SetVisible(False)
    return m


# LED centres along the chevron centreline: (2,-8) -> tip (-6,0) -> (2,8)
P0, P1, P2 = (2.0, -8.0), (-6.0, 0.0), (2.0, 8.0)
L = 2 * math.hypot(8, 8)
s_list = [3.5, 7.4, L / 2, L - 7.4, L - 3.5]   # 3.9 mm pitch on the arms


def on_centre(s):
    if s <= L / 2:
        t = s / (L / 2)
        return (P0[0] + (P1[0] - P0[0]) * t, P0[1] + (P1[1] - P0[1]) * t)
    t = (s - L / 2) / (L / 2)
    return (P1[0] + (P2[0] - P1[0]) * t, P1[1] + (P2[1] - P1[1]) * t)


angles = [45, 45, 90, 135, 135]       # local +x points back along the chain
led_fp = []
for i, s in enumerate(s_list):
    cx, cy = on_centre(s)
    led_fp.append((place(LED_FP, "D%d" % (i + 1), "WS2812B-2020", cx, cy, angles[i]), (cx, cy), angles[i]))


def local(c, ang, lx, ly):
    a = math.radians(ang)
    return (c[0] + lx * math.cos(a) + ly * math.sin(a), c[1] - lx * math.sin(a) + ly * math.cos(a))


# sanity: our local->board transform must agree with KiCad's pad placement
d1, c, a = led_fp[0]
for pad in d1.Pads():
    exp = {"1": (-0.915, -0.55), "2": (-0.915, 0.55), "3": (0.915, 0.55), "4": (0.915, -0.55)}[pad.GetNumber()]
    ex = local(c, a, *exp)
    got = pcbnew.ToMM(pad.GetPosition().x), pcbnew.ToMM(pad.GetPosition().y)
    assert abs(ex[0] - got[0]) < 0.01 and abs(ex[1] - got[1]) < 0.01, (pad.GetNumber(), ex, got)

J1 = place(PADS_FP, "J1", "WirePads 5V/D/GND", 2.25, -8.2, 0)
J2 = place(PADS_FP, "J2", "WirePads 5V/D/GND", 2.25, 8.2, 0)


def pad_xy(m, num):
    for p in m.Pads():
        if p.GetNumber() == num:
            return pcbnew.ToMM(p.GetPosition().x), pcbnew.ToMM(p.GetPosition().y), p.GetNet()
    raise KeyError(num)


def track(pts, width, net, layer=pcbnew.F_Cu):
    for a, b in zip(pts, pts[1:]):
        t = pcbnew.PCB_TRACK(board)
        t.SetStart(V(*a))
        t.SetEnd(V(*b))
        t.SetWidth(MM(width))
        t.SetLayer(layer)
        t.SetNet(net)
        board.Add(t)


def via(xy, net):
    v = pcbnew.PCB_VIA(board)
    v.SetPosition(V(*xy))
    v.SetWidth(MM(0.6))
    v.SetDrill(MM(0.3))
    v.SetNet(net)
    board.Add(v)


n5 = netinfo["+5V"]
ngnd = netinfo["GND"]
rail = []
for m, c, a in led_fp:
    x4, y4, _ = pad_xy(m, "4")
    r = local(c, a, 0.915, -1.6)
    track([(x4, y4), r], 0.4, n5)
    rail.append(r)
    x2, y2, _ = pad_xy(m, "2")
    g = local(c, a, -0.915, 1.55)
    track([(x2, y2), g], 0.4, ngnd)
    via(g, ngnd)

# 5 V rail on the outer side. Around the tip it follows a path 0.5 mm inside the board edge
# (arc of 0.5 mm about the tip vertex, then the line y - x = 8.707) so it stays outside the data line.
EDGE_IN = 9.414 - 0.5 * math.sqrt(2)          # offset outer-edge lines: x + y = -EDGE_IN, y - x = EDGE_IN
W1 = (-8.3, -EDGE_IN + 8.3)
W2 = (-8.3, EDGE_IN - 8.3)
W3 = (-6.0, EDGE_IN - 6.0)
j1p1 = pad_xy(J1, "1")[:2]
j2p1 = pad_xy(J2, "1")[:2]
track([j1p1, rail[0], rail[1]], 0.5, n5)
track([rail[1], rail[2], W1, W2, W3, rail[3]], 0.4, n5)
track([rail[3], rail[4], j2p1], 0.5, n5)

# data chain: DOUT leaves on the outer side, crosses to the next LED's DIN on the inner side
j1p2 = pad_xy(J1, "2")
j2p2 = pad_xy(J2, "2")
c3, a3 = led_fp[2][1], led_fp[2][2]
for i, (m, c, a) in enumerate(led_fp):
    din = pad_xy(m, "3")
    b = local(c, a, 1.515, 0.55)
    if i == 0:
        track([j1p2[:2], b, din[:2]], 0.2, din[2])
    else:
        track(prev + [b, din[:2]], 0.2, din[2])
    dout = pad_xy(m, "1")
    if i == 2:   # tip LED: go out short, then dip under its own GND pad and via
        aa = local(c, a, -1.3, -0.55)
        prev = [dout[:2], aa, (-6.0, 1.75), (-4.45, 1.75)]
    elif i == 4:
        aa = local(c, a, -1.515, -0.55)
        prev = [dout[:2], aa, (1.5, 7.3)]
    else:
        prev = [dout[:2], local(c, a, -1.515, -0.55)]
track(prev + [j2p2[:2]], 0.2, j2p2[2])

# ground plane on the bottom, covering the whole outline
zone = pcbnew.ZONE(board)
zone.SetLayer(pcbnew.B_Cu)
zone.SetNet(ngnd)
zone.Outline().AddOutline(poly.Outline(0))
zone.SetLocalClearance(MM(0.2))
zone.SetMinThickness(MM(0.2))
zone.SetPadConnection(pcbnew.ZONE_CONNECTION_FULL)
board.Add(zone)
pcbnew.ZONE_FILLER(board).Fill(board.Zones())

# silkscreen on the bottom, where the wires are soldered
for txt, x, y, ang in (("IN", 2.25, -6.7, 0), ("OUT", 2.25, 6.7, 0), ("WINGMAN", -1.6, 3.4, -45)):
    t = pcbnew.PCB_TEXT(board)
    t.SetText(txt)
    t.SetLayer(pcbnew.B_SilkS)
    t.SetPosition(V(x, y))
    t.SetTextSize(pcbnew.VECTOR2I(MM(0.8), MM(0.8)))
    t.SetTextThickness(MM(0.12))
    t.SetMirrored(True)
    t.SetTextAngleDegrees(ang)
    board.Add(t)

board.Save(PCB)
print("saved", PCB)
