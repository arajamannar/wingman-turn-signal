"""pcbnew helpers shared by the board build scripts (run with KiCad's Python)."""
import math
import os

import pcbnew

import kicad_gen as kg

MM = pcbnew.FromMM


def V(x, y):
    return pcbnew.VECTOR2I(MM(x), MM(y))


class Board:
    def __init__(self, path, nets, sym_uuid, lib_dir, thickness=1.0, layers=2):
        self.board = pcbnew.NewBoard(path)
        self.path = path
        self.lib_dir = lib_dir
        self.sym_uuid = sym_uuid
        b = self.board
        b.SetCopperLayerCount(layers)
        ds = b.GetDesignSettings()
        ds.SetBoardThickness(MM(thickness))
        ds.m_MinClearance = MM(0.15)
        ds.m_TrackMinWidth = MM(0.15)
        ds.m_ViasMinSize = MM(0.5)
        ds.m_MinThroughDrill = MM(0.3)
        ds.m_CopperEdgeClearance = MM(0.3)
        ds.m_HoleClearance = MM(0.25)
        nc = ds.m_NetSettings.GetDefaultNetclass()
        nc.SetClearance(MM(0.15))
        nc.SetTrackWidth(MM(0.2))
        nc.SetViaDiameter(MM(0.6))
        nc.SetViaDrill(MM(0.3))
        self.net = {}
        for name in nets:
            ni = pcbnew.NETINFO_ITEM(b, name)
            b.Add(ni)
            self.net[name] = ni
        self.pin_net = {(r, p): n for n, nodes in nets.items() for r, p in nodes}
        self.fp = {}

    # ---------------------------------------------------------- outline
    def outline_poly(self, poly):
        e = pcbnew.PCB_SHAPE(self.board, pcbnew.SHAPE_T_POLY)
        e.SetPolyShape(poly)
        e.SetLayer(pcbnew.Edge_Cuts)
        e.SetFilled(False)
        e.SetWidth(MM(0.05))
        self.board.Add(e)
        self.poly = poly

    @staticmethod
    def rect_poly(x0, y0, x1, y1):
        p = pcbnew.SHAPE_POLY_SET()
        p.NewOutline()
        for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1)):
            p.Append(MM(x), MM(y))
        return p

    # ---------------------------------------------------------- parts
    _cache = {}

    def _template(self, fpid, strip_front_silk):
        key = (fpid, strip_front_silk)
        if key not in Board._cache:
            lib, name = fpid.split(":")
            libpath = self.lib_dir if lib == "wingman" else os.path.join(kg.FP_DIR, lib + ".pretty")
            m = pcbnew.FootprintLoad(libpath, name)
            if m is None:
                raise FileNotFoundError(fpid)
            if strip_front_silk:
                for item in list(m.GraphicalItems()):
                    if item.GetLayer() == pcbnew.F_SilkS:
                        m.Remove(item)
            Board._cache[key] = m
        return Board._cache[key]

    def place(self, fpid, ref, value, x, y, angle=0, layer_back=False, strip_front_silk=False):
        lib, name = fpid.split(":")
        m = pcbnew.FOOTPRINT(self._template(fpid, strip_front_silk))
        m.SetFPID(pcbnew.LIB_ID(lib, name))
        m.SetReference(ref)
        m.SetValue(value)
        if ref in self.sym_uuid:
            m.SetPath(pcbnew.KIID_PATH("/" + self.sym_uuid[ref]))
        m.SetPosition(V(x, y))
        m.SetOrientationDegrees(angle)
        self.board.Add(m)
        if layer_back:
            m.Flip(m.GetPosition(), pcbnew.FLIP_DIRECTION_LEFT_RIGHT)
        for pad in m.Pads():
            n = self.pin_net.get((ref, pad.GetNumber()))
            if n:
                pad.SetNet(self.net[n])
        m.Reference().SetVisible(False)
        m.Value().SetVisible(False)
        self.fp[ref] = m
        return m

    def pad(self, ref, num):
        for p in self.fp[ref].Pads():
            if p.GetNumber() == str(num):
                return (pcbnew.ToMM(p.GetPosition().x), pcbnew.ToMM(p.GetPosition().y))
        raise KeyError((ref, num))

    def pad_net(self, ref, num):
        for p in self.fp[ref].Pads():
            if p.GetNumber() == str(num):
                return p.GetNet()
        raise KeyError((ref, num))

    # ---------------------------------------------------------- copper
    def track(self, pts, width, net, layer=pcbnew.F_Cu):
        if isinstance(net, str):
            net = self.net[net]
        for a, b in zip(pts, pts[1:]):
            t = pcbnew.PCB_TRACK(self.board)
            t.SetStart(V(*a))
            t.SetEnd(V(*b))
            t.SetWidth(MM(width))
            t.SetLayer(layer)
            t.SetNet(net)
            self.board.Add(t)

    def via(self, xy, net, d=0.6, drill=0.3):
        if isinstance(net, str):
            net = self.net[net]
        v = pcbnew.PCB_VIA(self.board)
        v.SetPosition(V(*xy))
        v.SetWidth(MM(d))
        v.SetDrill(MM(drill))
        v.SetNet(net)
        self.board.Add(v)

    def zone(self, net, layer, poly=None, clearance=0.2, priority=0):
        z = pcbnew.ZONE(self.board)
        z.SetLayer(layer)
        z.SetNet(self.net[net])
        z.Outline().AddOutline((poly or self.poly).Outline(0))
        z.SetLocalClearance(MM(clearance))
        z.SetMinThickness(MM(0.2))
        z.SetPadConnection(pcbnew.ZONE_CONNECTION_FULL)
        z.SetAssignedPriority(priority)
        self.board.Add(z)
        return z

    def text(self, txt, x, y, layer=pcbnew.B_SilkS, size=0.8, angle=0):
        t = pcbnew.PCB_TEXT(self.board)
        t.SetText(txt)
        t.SetLayer(layer)
        t.SetPosition(V(x, y))
        t.SetTextSize(pcbnew.VECTOR2I(MM(size), MM(size)))
        t.SetTextThickness(MM(size * 0.15))
        t.SetMirrored(layer in (pcbnew.B_SilkS, pcbnew.B_Cu))
        t.SetTextAngleDegrees(angle)
        self.board.Add(t)

    def save(self):
        pcbnew.ZONE_FILLER(self.board).Fill(self.board.Zones())
        self.board.Save(self.path)


def led_local(c, ang, lx, ly):
    a = math.radians(ang)
    return (c[0] + lx * math.cos(a) + ly * math.sin(a), c[1] - lx * math.sin(a) + ly * math.cos(a))


def drc(pcb_path, out_rpt):
    rc, out = kg.cli("pcb", "drc", "--schematic-parity", "--refill-zones", "--severity-all",
                     "--exit-code-violations", "-o", out_rpt, pcb_path)
    summary = [l for l in out.splitlines() if l.startswith("Found")]
    return rc, summary
